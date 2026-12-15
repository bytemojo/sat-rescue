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
    sr_job_t job;
    sr_job_reset(&job);
    sr_repair_t repair;
    sr_repair_reset(&repair);
    sr_pilot_t pilot;
    memset(&pilot, 0, sizeof pilot);
    pilot.level = 1;
    sr_state_msg_t st;
    memset(&st, 0, sizeof st);
    st.priority = SR_PRIO_FLIGHT;
    st.level = 1;
    st.link_up = 1;
    st.autopilot_on = 0;
    st.camera_on = 1;
    st.sensor_fault_on = 0;
    st.overload_on = 0;
    st.cfg.hog_count = 8;
    st.cfg.overload_seconds = 20;
    st.cfg.comms_drop_seconds = 8;
    st.cfg.comms_delay_ms = 0;
    st.cfg.comms_loss_pct = 0;
    st.cfg.sensor_noise_pct = 0;
    st.cfg.camera_restart_ms = 1500;
    st.cfg.flight_restart_ms = 1000;
    st.cfg.deadline_budget_us = 20000;
    uint64_t last_pilot = 0, last_frame = 0, camera_lost = 0;
    int camera_scoid = -1;
    uint32_t epoch = 0;
    int upset_pending = 0, auto_off = 0;       /* judge faults waiting to take effect */

    for (;;) {
        union { struct _pulse pulse; uint16_t type; sr_pilot_msg_t pm; sr_chaos_msg_t cm; sr_cfg_msg_t cfg; } msg;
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
            int link_lost = start - last_pilot > SR_PILOT_TIMEOUT_NS;
            if (link_lost) {                                  /* link lost: hold position */
                memset(cmd.u, 0, sizeof cmd.u);
                cmd.flags = SR_CMD_HOLD | (pilot.flags & SR_CMD_FLAT);
                cmd.flags |= pilot.flags & (SR_CMD_JOB | SR_CMD_AUTO);
                cmd.flags |= pilot.flags & (SR_CMD_REPAIR_STEP | SR_CMD_REPAIR_AUTO);
            }
            if (auto_off) cmd.flags &= ~SR_CMD_AUTO;          /* judge fault: autopilot dropped out */

            /* Send the thrust decided last cycle, receive fresh sensor readings. */
            sr_exchange_msg_t ex;
            memset(&ex, 0, sizeof ex);
            ex.type = SR_MSG_EXCHANGE;
            memcpy(ex.u, st.u, sizeof ex.u);
            ex.level = cmd.level;
            ex.isolate = (cmd.flags & (SR_CMD_ISOLATE | SR_CMD_AUTO)) && (st.alarms & SR_ALARM_THRUSTER);
            ex.restart = (cmd.flags & SR_CMD_RESTART) != 0;
            ex.upset = (uint32_t)upset_pending;               /* judge fault: corrupt the next readings */
            ex.sensor_fault = st.sensor_fault_on;
            ex.sensor_noise_pct = st.cfg.sensor_noise_pct;
            upset_pending = 0;
            pilot.flags &= ~SR_CMD_RESTART;                   /* one-shot */

            sr_world_reply_t rep;
            if (world == -1) world = name_open(SR_WORLD_NAME, 0);
            uint64_t t0 = sr_now_ns();
            if (world == -1 || MsgSend(world, &ex, sizeof ex, &rep, sizeof rep) == -1) {
                if (world != -1) { name_close(world); world = -1; }
                st.alarms = SR_ALARM_NO_WORLD;
            } else {
                st.world_ipc_us = (float)(sr_now_ns() - t0) / 1000.0f;
                if (rep.epoch != epoch) { sr_flight_reset(&fc); sr_job_reset(&job); sr_repair_reset(&repair); epoch = rep.epoch; }
                st.alarms = sr_flight_step(&fc, &rep.sensor, &cmd, st.u, (float)SR_FLIGHT_PERIOD_NS / 1e9f);
                memcpy(st.p, rep.truth_p, sizeof st.p);
                memcpy(st.v, rep.truth_v, sizeof st.v);
                memcpy(st.sensed_p, rep.sensor.p, sizeof st.sensed_p);
                memcpy(st.est_p, fc.p, sizeof st.est_p);
                st.faults = rep.faults;
                /* Service job runs here, in the flight computer, once the world reports DOCKED. */
                sr_job_step(&job, rep.outcome == SR_DOCKED, cmd.flags, rep.fuel, (float)SR_FLIGHT_PERIOD_NS / 1e9f);
                st.job_phase = job.phase;
                st.job_progress = sr_job_progress(&job);
                sr_repair_step(&repair, rep.outcome == SR_DOCKED, cmd.flags, (float)SR_FLIGHT_PERIOD_NS / 1e9f);
                st.repair_phase = repair.phase;
                st.repair_progress = sr_repair_progress(&repair);
                pilot.flags &= ~SR_CMD_REPAIR_STEP;
                st.fuel = rep.fuel - job.fuel_used;
                if (st.fuel < 0.0f) st.fuel = 0.0f;
                st.t = rep.t;
                st.outcome = rep.outcome;
                st.level = rep.level;
                st.rejected_readings = fc.rejected;
            }

            if (link_lost) st.alarms |= SR_ALARM_LINK;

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
        if (msg.type == SR_MSG_CFG && (size_t)info.msglen >= sizeof msg.cfg) {
            sr_cfg_msg_t *c = &msg.cfg;
            if (!strcmp(c->key, "hog_count")) st.cfg.hog_count = c->value;
            else if (!strcmp(c->key, "overload_seconds")) st.cfg.overload_seconds = c->value;
            else if (!strcmp(c->key, "comms_drop_seconds")) st.cfg.comms_drop_seconds = c->value;
            else if (!strcmp(c->key, "comms_delay_ms")) st.cfg.comms_delay_ms = c->value;
            else if (!strcmp(c->key, "comms_loss_pct")) st.cfg.comms_loss_pct = c->value;
            else if (!strcmp(c->key, "sensor_noise_pct")) st.cfg.sensor_noise_pct = c->value;
            else if (!strcmp(c->key, "camera_restart_ms")) st.cfg.camera_restart_ms = c->value;
            else if (!strcmp(c->key, "flight_restart_ms")) st.cfg.flight_restart_ms = c->value;
            else if (!strcmp(c->key, "deadline_budget_us")) st.cfg.deadline_budget_us = c->value;
            MsgReply(rcvid, EOK, &st.cfg, sizeof st.cfg);
            continue;
        }
        if (msg.type == SR_MSG_CHAOS && (size_t)info.msglen >= sizeof msg.cm) {   /* judge faults aimed at flight */
            sr_chaos_reply_t cr = { msg.cm.action, 0, 0, 0 };
            if (msg.cm.action == SR_CHAOS_CORRUPT_SENSOR) { upset_pending = 1; cr.ok = 1; }
            else if (msg.cm.action == SR_CHAOS_AUTOPILOT_OFF && (pilot.flags & SR_CMD_AUTO)) { auto_off = 1; cr.ok = 1; }
            else if (msg.cm.action == SR_CHAOS_AUTOPILOT_OFF_HELD) { auto_off = 1; pilot.flags &= ~SR_CMD_AUTO; st.autopilot_on = 0; cr.ok = 1; }
            else if (msg.cm.action == SR_CHAOS_AUTOPILOT_ON) { pilot.flags |= SR_CMD_AUTO; auto_off = 0; st.autopilot_on = 1; cr.ok = 1; }
            else if (msg.cm.action == SR_CHAOS_SENSOR_ON) { st.sensor_fault_on = 1; cr.ok = 1; }
            else if (msg.cm.action == SR_CHAOS_SENSOR_OFF) { st.sensor_fault_on = 0; cr.ok = 1; }
            else if (msg.cm.action == SR_CHAOS_COMMS_OFF) { st.link_up = 0; cr.ok = 1; }
            else if (msg.cm.action == SR_CHAOS_COMMS_ON) { st.link_up = 1; cr.ok = 1; }
            else if (msg.cm.action == SR_CHAOS_CAMERA_OFF) { st.camera_on = 0; st.camera_ok = 0; cr.ok = 1; }
            else if (msg.cm.action == SR_CHAOS_CAMERA_ON) { st.camera_on = 1; cr.ok = 1; }
            else if (msg.cm.action == SR_CHAOS_OVERLOAD_ON) { st.overload_on = 1; cr.ok = 1; }
            else if (msg.cm.action == SR_CHAOS_OVERLOAD_OFF) { st.overload_on = 0; cr.ok = 1; }
            MsgReply(rcvid, EOK, &cr, sizeof cr);
            continue;
        }
        if (msg.type != SR_MSG_PILOT || (size_t)info.msglen < sizeof msg.pm) { MsgError(rcvid, ENOSYS); continue; }

        int switch_mode = -1;
        if (sr_pilot_valid(&msg.pm.pilot)) {
            uint32_t pending = pilot.flags & SR_CMD_RESTART;
            pilot = msg.pm.pilot;
            pilot.flags |= pending;
            if (!(pilot.flags & SR_CMD_AUTO)) auto_off = 0;   /* the pilot has taken control; may re-engage */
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
