/*
 * flight - the repair robot's brain. 50 Hz: read sensors from the world,
 * filter them, detect faults, apply the collision guard, fire thrusters.
 * Also watches the camera through its heartbeat pulses and the kernel's
 * disconnect pulse, which arrives when the camera process dies.
 * QNX APIs: name_open, MsgSend, name_close, MsgReceive, MsgReply, ConnectDetach.
 */
#include "rt.h"
#include "protocol.h"

#define CAMERA_SILENT_NS 500000000ULL

int main(void)
{
    sr_loop_t loop;
    sr_start(&loop, SR_FLIGHT_NAME, SR_PRIO_FLIGHT, SR_FLIGHT_PERIOD_NS);

    int world = -1;
    sr_flight_t fc;
    sr_flight_reset(&fc);
    sr_pilot_t pilot;
    memset(&pilot, 0, sizeof pilot);
    pilot.level = 1;
    sr_state_msg_t st;
    memset(&st, 0, sizeof st);
    st.priority = SR_PRIO_FLIGHT;
    st.level = 1;
    uint64_t last_pilot = 0, last_frame = 0, camera_lost = 0;
    int camera_scoid = -1;
    uint32_t epoch = 0;

    for (;;) {
        union { struct _pulse pulse; uint16_t type; sr_pilot_msg_t pm; } msg;
        struct _msg_info info;
        rcvid_t rcvid = MsgReceive(loop.chid, &msg, sizeof msg, &info);
        if (rcvid == -1) { perror("flight: MsgReceive"); continue; }

        if (rcvid == 0) {
            if (msg.pulse.code == _PULSE_CODE_DISCONNECT) {
                if (msg.pulse.scoid == camera_scoid) {          /* camera process died */
                    camera_scoid = -1;
                    if (st.camera_ok) { st.camera_ok = 0; st.camera_crashes++; camera_lost = sr_now_ns(); }
                }
                ConnectDetach(msg.pulse.scoid);
                continue;
            }
            if (msg.pulse.code == SR_PULSE_CAMERA) {
                uint64_t now = sr_now_ns();
                camera_scoid = msg.pulse.scoid;
                last_frame = now;
                st.camera_frames++;
                if (!st.camera_ok && camera_lost) st.camera_down_ms = (uint32_t)((now - camera_lost) / 1000000);
                st.camera_ok = 1;
                continue;
            }
            if (msg.pulse.code != SR_PULSE_TICK) continue;

            uint64_t start = sr_now_ns();
            if (!sr_tick_begin(start, &loop.release, loop.period, &st.deadline_misses)) continue;
            uint64_t late = start > loop.release ? start - loop.release : 0;

            if (st.camera_ok && start - last_frame > CAMERA_SILENT_NS) {   /* hung */
                st.camera_ok = 0;
                camera_lost = last_frame;
            }

            sr_pilot_t cmd = pilot;
            if (start - last_pilot > SR_PILOT_TIMEOUT_NS) {   /* link lost: hold position */
                memset(cmd.u, 0, sizeof cmd.u);
                cmd.flags = SR_CMD_HOLD | (pilot.flags & SR_CMD_FLAT);
            }

            /* Send the thrust decided last cycle, receive fresh sensor readings. */
            sr_exchange_msg_t ex;
            memset(&ex, 0, sizeof ex);
            ex.type = SR_MSG_EXCHANGE;
            memcpy(ex.u, st.u, sizeof ex.u);
            ex.level = cmd.level;
            ex.isolate = (cmd.flags & (SR_CMD_ISOLATE | SR_CMD_AUTO)) && (st.alarms & SR_ALARM_THRUSTER);
            ex.restart = (cmd.flags & SR_CMD_RESTART) != 0;
            pilot.flags &= ~SR_CMD_RESTART;                   /* one-shot */

            sr_world_reply_t rep;
            if (world == -1) world = name_open(SR_WORLD_NAME, 0);
            uint64_t t0 = sr_now_ns();
            if (world == -1 || MsgSend(world, &ex, sizeof ex, &rep, sizeof rep) == -1) {
                if (world != -1) { name_close(world); world = -1; }
                st.alarms = SR_ALARM_NO_WORLD;
            } else {
                st.world_ipc_us = (float)(sr_now_ns() - t0) / 1000.0f;
                if (rep.epoch != epoch) { sr_flight_reset(&fc); epoch = rep.epoch; }
                st.alarms = sr_flight_step(&fc, &rep.sensor, &cmd, st.u, (float)SR_FLIGHT_PERIOD_NS / 1e9f);
                memcpy(st.p, rep.truth_p, sizeof st.p);
                memcpy(st.v, rep.truth_v, sizeof st.v);
                memcpy(st.sensed_p, rep.sensor.p, sizeof st.sensed_p);
                memcpy(st.est_p, fc.p, sizeof st.est_p);
                st.faults = rep.faults;
                st.fuel = rep.fuel;
                st.t = rep.t;
                st.outcome = rep.outcome;
                st.level = rep.level;
                st.rejected_readings = fc.rejected;
            }

            uint64_t end = sr_now_ns();
            st.exec_us = (uint32_t)((end - start) / 1000);
            st.jitter_us = (uint32_t)(late / 1000);
            if (st.jitter_us > st.jitter_max_us) st.jitter_max_us = st.jitter_us;
            if (end > loop.release + loop.period) st.deadline_misses++;
            loop.release += loop.period;
            continue;
        }
        if (msg.type == _IO_CONNECT) { MsgReply(rcvid, EOK, NULL, 0); continue; }
        if (msg.type == SR_MSG_QUERY) { MsgReply(rcvid, EOK, &st, sizeof st); continue; }
        if (msg.type != SR_MSG_PILOT || (size_t)info.msglen < sizeof msg.pm) { MsgError(rcvid, ENOSYS); continue; }

        int switch_mode = -1;
        if (sr_pilot_valid(&msg.pm.pilot)) {
            uint32_t pending = pilot.flags & SR_CMD_RESTART;
            pilot = msg.pm.pilot;
            pilot.flags |= pending;
            last_pilot = sr_now_ns();
            uint32_t flat = (pilot.flags & SR_CMD_FLAT) != 0;
            if (flat != st.flat) switch_mode = (int)flat;
            if (msg.pm.pilot.flags & SR_CMD_RESTART) st.jitter_max_us = st.deadline_misses = 0;
        } else {
            st.bad_cmds++;
        }
        st.seq = msg.pm.seq;
        MsgReply(rcvid, EOK, &st, sizeof st);

        if (switch_mode >= 0) {       /* the experiment: same priority as the CPU hogs, or above */
            st.flat = (uint32_t)switch_mode;
            st.priority = st.flat ? SR_HOG_PRIORITY : SR_PRIO_FLIGHT;
            sr_set_priority("flight", st.priority, st.flat ? SCHED_RR : SCHED_FIFO);
            sr_arm(&loop, st.priority);
            st.jitter_max_us = st.deadline_misses = 0;
        }
    }
}
