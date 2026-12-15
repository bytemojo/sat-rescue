/*
 * world - pretends to be space: orbital motion, sensors and faults.
 * It keeps time by its own timer, so space carries on if other programs stall.
 * QNX APIs: MsgReceive, MsgReply, MsgError, ConnectDetach (see also common/rt.h).
 */
#include "rt.h"
#include "protocol.h"

int main(void)
{
    sr_loop_t loop;
    sr_start(&loop, SR_WORLD_NAME, SR_PRIO_WORLD, SR_WORLD_PERIOD_NS);

    sr_world_t world;
    sr_world_reset(&world, 1);
    float thrust[3] = { 0, 0, 0 };
    uint32_t isolate = 0, epoch = 1;
    uint64_t last_cmd = 0;

    for (;;) {
        union { struct _pulse pulse; uint16_t type; sr_exchange_msg_t ex; } msg;
        struct _msg_info info;
        rcvid_t rcvid = MsgReceive(loop.chid, &msg, sizeof msg, &info);
        if (rcvid == -1) { perror("world: MsgReceive"); continue; }

        if (rcvid == 0) {
            if (msg.pulse.code == SR_PULSE_TICK) {
                if (sr_now_ns() - last_cmd > SR_PILOT_TIMEOUT_NS) memset(thrust, 0, sizeof thrust);
                sr_world_step(&world, thrust, (int)isolate, (float)SR_WORLD_PERIOD_NS / 1e9f);
            } else if (msg.pulse.code == _PULSE_CODE_DISCONNECT) {
                ConnectDetach(msg.pulse.scoid);
            }
            continue;
        }
        if (msg.type == _IO_CONNECT) { MsgReply(rcvid, EOK, NULL, 0); continue; }
        if (msg.type != SR_MSG_EXCHANGE || (size_t)info.msglen < sizeof msg.ex) { MsgError(rcvid, ENOSYS); continue; }

        if (msg.ex.restart || msg.ex.level != world.level) {
            sr_world_reset(&world, msg.ex.level);
            epoch++;
            memset(thrust, 0, sizeof thrust);
            isolate = 0;
        } else {
            memcpy(thrust, msg.ex.u, sizeof thrust);
            isolate = msg.ex.isolate;
        }
        last_cmd = sr_now_ns();

        if (msg.ex.upset) sr_world_inject_upset(&world, SR_UPSET_TICKS);   /* judge fault, relayed by flight */
        sr_world_set_sensor_fault(&world, msg.ex.sensor_fault);
        sr_world_set_sensor_noise(&world, msg.ex.sensor_noise_pct);

        sr_world_reply_t rep;
        memset(&rep, 0, sizeof rep);
        rep.faults = sr_world_sense(&world, &rep.sensor);
        memcpy(rep.truth_p, world.p, sizeof rep.truth_p);
        memcpy(rep.truth_v, world.v, sizeof rep.truth_v);
        rep.fuel = world.fuel;
        rep.t = world.t;
        rep.outcome = world.outcome;
        rep.level = world.level;
        rep.stuck_closed = (uint32_t)world.stuck_closed;
        rep.epoch = epoch;
        MsgReply(rcvid, EOK, &rep, sizeof rep);
    }
}
