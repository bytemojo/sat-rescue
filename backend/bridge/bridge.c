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
    sr_chaos_reply_t rep = { cmd->action, 0, 0 };
    if (super_coid == -1) super_coid = name_open(SR_SUPER_NAME, 0);
    if (super_coid != -1 && MsgSend(super_coid, cmd, sizeof *cmd, &rep, sizeof rep) == -1) {
        name_close(super_coid);
        super_coid = -1;
        rep.ok = 0;
    }
    char out[128];
    int n = snprintf(out, sizeof out, "{\"source\":\"qnx\",\"event\":%u,\"ok\":%u,\"hogs\":%u}\n",
                     (unsigned)cmd->action, (unsigned)rep.ok, (unsigned)rep.hogs);
    return send_all(fd, out, (size_t)n);
}

static int handle_line(int fd, const char *line)
{
    sr_pilot_msg_t cmd;
    sr_chaos_msg_t chaos;
    sr_state_msg_t state;
    char out[1024];

    if (sr_parse_chaos(line, &chaos) == 0) return handle_chaos(fd, &chaos);
    if (sr_parse_pilot(line, &cmd) == -1) return 0;          /* ignore junk */

    if (flight == -1) flight = name_open(SR_FLIGHT_NAME, 0);
    if (flight != -1) {
        double t0 = now_us();
        if (MsgSend(flight, &cmd, sizeof cmd, &state, sizeof state) != -1) {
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
