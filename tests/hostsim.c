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
        sr_world_t w; sr_flight_t f; sr_pilot_t pilot = { {0,0,0}, 0, 1 };
        sr_state_msg_t st; memset(&st, 0, sizeof st);
        st.camera_ok = 1;
        sr_world_reset(&w, 1); sr_flight_reset(&f);
        double next = now();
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
                    if (!sr_parse_pilot(s, &m) && sr_pilot_valid(&m.pilot)) {
                        pilot = m.pilot; st.seq = m.seq;
                        if ((pilot.flags & SR_CMD_RESTART) || pilot.level != w.level) { sr_world_reset(&w, pilot.level); sr_flight_reset(&f); }
                        char out[1024];
                        int len = sr_format_state(out, sizeof out, &st, "mock", 0);
                        if (send(fd, out, (size_t)len, 0) < 0) break;
                    }
                    s = nl + 1;
                }
                used = strlen(s); memmove(buf, s, used);
            }
            while (now() >= next) {                       /* 50 Hz */
                sr_sensor_t sn;
                st.faults = sr_world_sense(&w, &sn);
                st.alarms = sr_flight_step(&f, &sn, &pilot, st.u, 0.02f);
                int iso = (pilot.flags & (SR_CMD_ISOLATE | SR_CMD_AUTO)) && (st.alarms & SR_ALARM_THRUSTER);
                sr_world_step(&w, st.u, iso, 0.01f);
                sr_world_step(&w, st.u, iso, 0.01f);
                memcpy(st.p, w.p, sizeof st.p); memcpy(st.v, w.v, sizeof st.v);
                memcpy(st.sensed_p, sn.p, sizeof st.sensed_p); memcpy(st.est_p, f.p, sizeof st.est_p);
                st.fuel = w.fuel; st.t = w.t; st.outcome = w.outcome; st.level = w.level;
                st.rejected_readings = f.rejected;
                next += 0.02;
            }
        }
        close(fd);
    }
}
