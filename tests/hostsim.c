/* Test server for machines without QNX: the same core logic over TCP on port 9001.
 * It labels itself "mock" and reports no timing. Linux/macOS only.
 * cc -Ibackend/common tests/hostsim.c backend/common/core.c backend/common/wire.c -lm -o hostsim */
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>
#include "wire.h"

static double now(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }

int main(void)
{
    int one = 1, ls = socket(AF_INET, SOCK_STREAM, 0);
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(9001) };
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);
    if (bind(ls, (struct sockaddr *)&a, sizeof a) || listen(ls, 1)) { perror("hostsim"); return 1; }

    for (;;) {
        int fd = accept(ls, NULL, NULL);
        sr_job_t job; sr_world_t w; sr_flight_t f; sr_pilot_t pilot = { {0,0,0}, 0, 1 };
        sr_repair_t repair;
        sr_state_msg_t st; memset(&st, 0, sizeof st);
        st.camera_ok = 1;
        st.link_up = 1;
        st.camera_on = 1;
        st.autopilot_on = 0;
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
        sr_world_reset(&w, 1); sr_flight_reset(&f); sr_job_reset(&job); sr_repair_reset(&repair);
        double next = now();
        double drop_until = 0, down_until = 0, last_pilot = now();   /* judge faults: comms drop, flight killed */
        int comms_held = 0, sensor_held = 0, overload_held = 0;
        int auto_off = 0;
        char buf[512]; size_t used = 0;
        for (;;) {
            struct pollfd pf = { fd, POLLIN, 0 };
            if (poll(&pf, 1, 5) > 0) {
                ssize_t n = recv(fd, buf + used, sizeof buf - 1 - used, 0);
                if (n <= 0) break;
                used += (size_t)n; buf[used] = 0;
                char *s = buf, *nl;
                while ((nl = strchr(s, '\n'))) {
                    *nl = 0;
                    sr_pilot_msg_t m;
                    sr_chaos_msg_t cx;
                    sr_cfg_msg_t cfg;
                    char out[1024];
                    int len = 0;
                    if (!sr_parse_chaos(s, &cx)) {                       /* judge faults, same actions as on QNX */
                        unsigned ok = 0, secs = 0;
                        if (cx.action == SR_CHAOS_COMMS_DROP) { drop_until = now() + SR_COMMS_DROP_SECONDS; ok = 1; secs = SR_COMMS_DROP_SECONDS; }
                        else if (cx.action == SR_CHAOS_CORRUPT_SENSOR) { sr_world_inject_upset(&w, SR_UPSET_TICKS); ok = 1; }
                        else if (cx.action == SR_CHAOS_AUTOPILOT_OFF && (pilot.flags & SR_CMD_AUTO)) { auto_off = 1; ok = 1; }
                        else if (cx.action == SR_CHAOS_COMMS_OFF) { comms_held = 1; st.link_up = 0; ok = 1; }
                        else if (cx.action == SR_CHAOS_COMMS_ON) { comms_held = 0; st.link_up = 1; ok = 1; }
                        else if (cx.action == SR_CHAOS_AUTOPILOT_OFF_HELD) { auto_off = 1; pilot.flags &= ~SR_CMD_AUTO; st.autopilot_on = 0; ok = 1; }
                        else if (cx.action == SR_CHAOS_AUTOPILOT_ON) { pilot.flags |= SR_CMD_AUTO; auto_off = 0; st.autopilot_on = 1; ok = 1; }
                        else if (cx.action == SR_CHAOS_SENSOR_OFF) { sensor_held = 0; st.sensor_fault_on = 0; ok = 1; }
                        else if (cx.action == SR_CHAOS_SENSOR_ON) { sensor_held = 1; st.sensor_fault_on = 1; ok = 1; }
                        else if (cx.action == SR_CHAOS_CAMERA_OFF) { st.camera_on = 0; st.camera_ok = 0; ok = 1; }
                        else if (cx.action == SR_CHAOS_CAMERA_ON) { st.camera_on = 1; st.camera_ok = 1; ok = 1; }
                        else if (cx.action == SR_CHAOS_OVERLOAD_ON) { overload_held = 1; st.overload_on = 1; ok = 1; }
                        else if (cx.action == SR_CHAOS_OVERLOAD_OFF) { overload_held = 0; st.overload_on = 0; ok = 1; }
                        else if (cx.action == SR_CHAOS_KILL_FLIGHT) {      /* flight restarts from scratch after 1 s */
                            down_until = now() + SR_FLIGHT_RESTART_DELAY_NS / 1e9; sr_flight_reset(&f); sr_job_reset(&job); sr_repair_reset(&repair); ok = 1;
                        }
                        len = snprintf(out, sizeof out, "{\"source\":\"mock\",\"event\":%u,\"ok\":%u,\"hogs\":0,\"secs\":%u}\n", cx.action, ok, secs);
                        if (send(fd, out, (size_t)len, 0) < 0) break;
                    } else if (!sr_parse_cfg(s, &cfg)) {
                        if (!strcmp(cfg.key, "hog_count")) st.cfg.hog_count = cfg.value;
                        else if (!strcmp(cfg.key, "overload_seconds")) st.cfg.overload_seconds = cfg.value;
                        else if (!strcmp(cfg.key, "comms_drop_seconds")) st.cfg.comms_drop_seconds = cfg.value;
                        else if (!strcmp(cfg.key, "comms_delay_ms")) st.cfg.comms_delay_ms = cfg.value;
                        else if (!strcmp(cfg.key, "comms_loss_pct")) st.cfg.comms_loss_pct = cfg.value;
                        else if (!strcmp(cfg.key, "sensor_noise_pct")) st.cfg.sensor_noise_pct = cfg.value;
                        else if (!strcmp(cfg.key, "camera_restart_ms")) st.cfg.camera_restart_ms = cfg.value;
                        else if (!strcmp(cfg.key, "flight_restart_ms")) st.cfg.flight_restart_ms = cfg.value;
                        else if (!strcmp(cfg.key, "deadline_budget_us")) st.cfg.deadline_budget_us = cfg.value;
                        len = snprintf(out, sizeof out, "{\"source\":\"mock\",\"event\":\"cfg\",\"ok\":1,\"key\":\"%s\",\"value\":%u}\n", cfg.key, cfg.value);
                        if (send(fd, out, (size_t)len, 0) < 0) break;
                    } else if (!sr_parse_pilot(s, &m) && sr_pilot_valid(&m.pilot)) {
                        if (now() < down_until) {                        /* flight process is dead */
                            len = snprintf(out, sizeof out, "{\"source\":\"mock\",\"error\":\"flight_unavailable\"}\n");
                        } else {
                            if (!comms_held && now() >= drop_until) {    /* otherwise the command never arrives */
                                pilot = m.pilot; st.seq = m.seq; last_pilot = now();
                                st.autopilot_on = (pilot.flags & SR_CMD_AUTO) ? 1 : 0;
                                if (!(pilot.flags & SR_CMD_AUTO)) auto_off = 0;
                                if ((pilot.flags & SR_CMD_RESTART) || pilot.level != w.level) { sr_world_reset(&w, pilot.level); sr_flight_reset(&f); sr_job_reset(&job); sr_repair_reset(&repair); }
                            }
                            len = sr_format_state(out, sizeof out, &st, "mock", 0);
                        }
                        if (send(fd, out, (size_t)len, 0) < 0) break;
                    }
                    s = nl + 1;
                }
                used = strlen(s); memmove(buf, s, used);
            }
            while (now() >= next) {                       /* 50 Hz */
                if (now() < down_until) {                 /* flight is dead: no thrust reaches the world */
                    float zero[3] = { 0, 0, 0 };
                    sr_world_step(&w, zero, 0, 0.01f); sr_world_step(&w, zero, 0, 0.01f);
                    next += 0.02;
                    continue;
                }
                sr_sensor_t sn;
                sr_world_set_sensor_fault(&w, sensor_held);
                sr_world_set_sensor_noise(&w, st.cfg.sensor_noise_pct);
                st.faults = sr_world_sense(&w, &sn);
                sr_pilot_t cmd = pilot;
                int link_lost = now() - last_pilot > 0.3;
                st.link_up = !comms_held && now() >= drop_until ? 1 : 0;
                if (link_lost) { memset(cmd.u, 0, sizeof cmd.u); cmd.flags = SR_CMD_HOLD | (pilot.flags & SR_CMD_FLAT); }
                if (auto_off) cmd.flags &= ~SR_CMD_AUTO;
                st.alarms = sr_flight_step(&f, &sn, &cmd, st.u, 0.02f);
                if (link_lost) st.alarms |= SR_ALARM_LINK;
                int iso = (cmd.flags & (SR_CMD_ISOLATE | SR_CMD_AUTO)) && (st.alarms & SR_ALARM_THRUSTER);
                sr_world_step(&w, st.u, iso, 0.01f);
                sr_world_step(&w, st.u, iso, 0.01f);
                memcpy(st.p, w.p, sizeof st.p); memcpy(st.v, w.v, sizeof st.v);
                memcpy(st.sensed_p, sn.p, sizeof st.sensed_p); memcpy(st.est_p, f.p, sizeof st.est_p);
                sr_job_step(&job, w.outcome == SR_DOCKED, cmd.flags, w.fuel, 0.02f);
                st.job_phase = job.phase; st.job_progress = sr_job_progress(&job);
                sr_repair_step(&repair, w.outcome == SR_DOCKED, cmd.flags, 0.02f);
                st.repair_phase = repair.phase; st.repair_progress = sr_repair_progress(&repair);
                st.fuel = w.fuel - job.fuel_used; if (st.fuel < 0) st.fuel = 0;
                st.t = w.t; st.outcome = w.outcome; st.level = w.level;
                st.rejected_readings = f.rejected;
                next += 0.02;
            }
        }
        close(fd);
    }
}
