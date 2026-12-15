/*
 * bridge - connects the host (TCP, text lines) to the flight computer
 * (QNX native message passing). It holds no flight logic.
 *
 * QNX APIs: name_open, MsgSend, name_close.   Link with -lsocket.
 */
#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <arpa/inet.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/socket.h>

#include "wire.h"

#define PORT 9000

static int flight = -1, super_coid = -1;
static double drop_until_us = 0;      /* judge fault: pilot commands are not forwarded until then */
static int comms_held_down = 0;
static uint32_t comms_drop_seconds = SR_COMMS_DROP_SECONDS;
static uint32_t comms_delay_ms = 0;
static uint32_t comms_loss_pct = 0;

static double now_us(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e6 + (double)ts.tv_nsec / 1e3;
}

static int send_all(int fd, const char *p, size_t n)
{
    while (n > 0) {
        ssize_t w = send(fd, p, n, 0);
        if (w <= 0) return -1;
        p += w;
        n -= (size_t)w;
    }
    return 0;
}

static int handle_chaos(int fd, const sr_chaos_msg_t *cmd)
{
    sr_chaos_reply_t rep = { cmd->action, 0, 0, 0 };
    if (cmd->action == SR_CHAOS_COMMS_DROP) {                 /* handled here: the bridge IS the link */
        drop_until_us = now_us() + (double)comms_drop_seconds * 1e6;
        rep.ok = 1;
        rep.secs = comms_drop_seconds;
    } else if (cmd->action == SR_CHAOS_COMMS_OFF) {
        comms_held_down = 1;
        drop_until_us = 0;
        rep.ok = 1;
        if (flight == -1) flight = name_open(SR_FLIGHT_NAME, 0);
        if (flight != -1) MsgSend(flight, cmd, sizeof *cmd, &rep, sizeof rep);
    } else if (cmd->action == SR_CHAOS_COMMS_ON) {
        comms_held_down = 0;
        drop_until_us = 0;
        rep.ok = 1;
        if (flight == -1) flight = name_open(SR_FLIGHT_NAME, 0);
        if (flight != -1) MsgSend(flight, cmd, sizeof *cmd, &rep, sizeof rep);
    } else if (cmd->action == SR_CHAOS_CORRUPT_SENSOR ||
               cmd->action == SR_CHAOS_AUTOPILOT_OFF ||
               cmd->action == SR_CHAOS_AUTOPILOT_OFF_HELD ||
               cmd->action == SR_CHAOS_AUTOPILOT_ON ||
               cmd->action == SR_CHAOS_SENSOR_OFF ||
               cmd->action == SR_CHAOS_SENSOR_ON ||
               cmd->action == SR_CHAOS_CAMERA_OFF ||
               cmd->action == SR_CHAOS_CAMERA_ON ||
               cmd->action == SR_CHAOS_OVERLOAD_ON ||
               cmd->action == SR_CHAOS_OVERLOAD_OFF) {
        if (flight == -1) flight = name_open(SR_FLIGHT_NAME, 0);       /* flight owns these two */
        if (flight != -1 && MsgSend(flight, cmd, sizeof *cmd, &rep, sizeof rep) == -1) {
            name_close(flight);
            flight = -1;
            rep.ok = 0;
        }
        if (cmd->action == SR_CHAOS_CAMERA_OFF || cmd->action == SR_CHAOS_CAMERA_ON ||
            cmd->action == SR_CHAOS_OVERLOAD_ON || cmd->action == SR_CHAOS_OVERLOAD_OFF) {
            if (super_coid == -1) super_coid = name_open(SR_SUPER_NAME, 0);
            if (super_coid != -1) {
                sr_chaos_reply_t super_rep = rep;
                if (MsgSend(super_coid, cmd, sizeof *cmd, &super_rep, sizeof super_rep) == -1) rep.ok = 0;
                else if (!super_rep.ok) rep.ok = 0;
            } else rep.ok = 0;
        }
    } else {                                                   /* camera, overload, kill flight: supervisor */
        if (super_coid == -1) super_coid = name_open(SR_SUPER_NAME, 0);
        if (super_coid != -1 && MsgSend(super_coid, cmd, sizeof *cmd, &rep, sizeof rep) == -1) {
            name_close(super_coid);
            super_coid = -1;
            rep.ok = 0;
        }
    }
    char out[160];
    int n = snprintf(out, sizeof out, "{\"source\":\"qnx\",\"event\":%u,\"ok\":%u,\"hogs\":%u,\"secs\":%u}\n",
                     (unsigned)cmd->action, (unsigned)rep.ok, (unsigned)rep.hogs, (unsigned)rep.secs);
    return send_all(fd, out, (size_t)n);
}

static int handle_line(int fd, const char *line)
{
    sr_pilot_msg_t cmd;
    sr_chaos_msg_t chaos;
    sr_cfg_msg_t cfg;
    sr_state_msg_t state;
    char out[1024];

    if (sr_parse_chaos(line, &chaos) == 0) return handle_chaos(fd, &chaos);
    if (sr_parse_cfg(line, &cfg) == 0) {
        if (flight == -1) flight = name_open(SR_FLIGHT_NAME, 0);
        sr_cfg_t active;
        memset(&active, 0, sizeof active);
        if (flight != -1 && MsgSend(flight, &cfg, sizeof cfg, &active, sizeof active) != -1) {
            if (!strcmp(cfg.key, "comms_drop_seconds")) comms_drop_seconds = cfg.value;
            if (!strcmp(cfg.key, "comms_delay_ms")) comms_delay_ms = cfg.value;
            if (!strcmp(cfg.key, "comms_loss_pct")) comms_loss_pct = cfg.value;
            if (!strcmp(cfg.key, "hog_count") || !strcmp(cfg.key, "overload_seconds") ||
                !strcmp(cfg.key, "camera_restart_ms") || !strcmp(cfg.key, "flight_restart_ms")) {
                if (super_coid == -1) super_coid = name_open(SR_SUPER_NAME, 0);
                if (super_coid != -1) MsgSend(super_coid, &cfg, sizeof cfg, &active, sizeof active);
            }
            char out[512];
            int n = snprintf(out, sizeof out,
                "{\"source\":\"qnx\",\"event\":\"cfg\",\"ok\":1,\"key\":\"%s\",\"value\":%u}\n",
                cfg.key, (unsigned)cfg.value);
            return send_all(fd, out, (size_t)n);
        }
        const char down[] = "{\"source\":\"qnx\",\"event\":\"cfg\",\"ok\":0}\n";
        return send_all(fd, down, sizeof down - 1);
    }
    if (sr_parse_pilot(line, &cmd) == -1) return 0;          /* ignore junk */

    if (flight == -1) flight = name_open(SR_FLIGHT_NAME, 0);
    if (flight != -1) {
        double t0 = now_us();
        int dropped = comms_held_down || t0 < drop_until_us; /* judge fault: pilot commands do not get through */
        if (!dropped && comms_loss_pct > 0 && (uint32_t)(rand() % 100) < comms_loss_pct) dropped = 1;
        if (!dropped && comms_delay_ms > 0) usleep((useconds_t)comms_delay_ms * 1000);
        sr_query_msg_t query = { SR_MSG_QUERY, 0 };          /* read-only, so telemetry still flows and flight keeps its own counsel */
        int rc = dropped ? MsgSend(flight, &query, sizeof query, &state, sizeof state)
                         : MsgSend(flight, &cmd, sizeof cmd, &state, sizeof state);
        if (rc != -1) {
            double ipc = now_us() - t0;                      /* real round trip */
            int n = sr_format_state(out, sizeof out, &state, "qnx", ipc);
            return send_all(fd, out, (size_t)n);
        }
        perror("bridge: MsgSend");
        name_close(flight);                                  /* reconnect next time */
        flight = -1;
    }
    static const char down[] = "{\"source\":\"qnx\",\"error\":\"flight_unavailable\"}\n";
    return send_all(fd, down, sizeof down - 1);
}

static void serve(int fd)
{
    char buf[512];
    size_t used = 0;

    for (;;) {
        ssize_t n = recv(fd, buf + used, sizeof buf - 1 - used, 0);
        if (n <= 0) return;
        used += (size_t)n;
        buf[used] = '\0';

        char *start = buf, *nl;
        while ((nl = strchr(start, '\n')) != NULL) {
            *nl = '\0';
            if (handle_line(fd, start) == -1) return;
            start = nl + 1;
        }
        used = strlen(start);
        memmove(buf, start, used);
        if (used >= sizeof buf - 1) used = 0;                /* oversize line */
    }
}

int main(void)
{
    signal(SIGPIPE, SIG_IGN);

    struct sched_param sp;                     /* above the hogs, so the link stays usable */
    memset(&sp, 0, sizeof sp);
    sp.sched_priority = SR_PRIO_BRIDGE;
    pthread_setschedparam(pthread_self(), SCHED_RR, &sp);

    int ls = socket(AF_INET, SOCK_STREAM, 0);
    if (ls == -1) { perror("bridge: socket (is networking up?)"); return 1; }
    int one = 1;
    setsockopt(ls, SOL_SOCKET, SO_REUSEADDR, &one, sizeof one);

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof addr);
    addr.sin_family = AF_INET;
    addr.sin_addr.s_addr = htonl(INADDR_ANY);
    addr.sin_port = htons(PORT);
    if (bind(ls, (struct sockaddr *)&addr, sizeof addr) == -1 || listen(ls, 1) == -1) {
        perror("bridge: bind/listen");
        return 1;
    }
    printf("bridge: listening on port %d\n", PORT);

    for (;;) {
        int fd = accept(ls, NULL, NULL);
        if (fd == -1) { perror("bridge: accept"); continue; }
        setsockopt(fd, IPPROTO_TCP, TCP_NODELAY, &one, sizeof one);
        printf("bridge: host connected\n");
        serve(fd);
        close(fd);
        printf("bridge: host disconnected\n");
    }
}
