/* QNX helpers: priority, name, periodic pulse.
 * QNX APIs: pthread_setschedparam, name_attach, ConnectAttach,
 *           SIGEV_PULSE_INIT, timer_create, timer_settime, timer_delete. */
#ifndef SR_RT_H
#define SR_RT_H
#include <errno.h>
#include <pthread.h>
#include <sched.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/neutrino.h>

#define SR_PULSE_TICK (_PULSE_CODE_MINAVAIL + 1)

typedef struct {
    int      chid, coid;
    timer_t  timer;
    int      armed;
    uint64_t period, release;      /* release = when the next tick is due */
} sr_loop_t;

static inline uint64_t sr_now_ns(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000000000ULL + (uint64_t)ts.tv_nsec;
}

static inline void sr_set_priority(const char *who, int priority, int policy)
{
    struct sched_param sp;
    memset(&sp, 0, sizeof sp);
    sp.sched_priority = priority;
    int rc = pthread_setschedparam(pthread_self(), policy, &sp);
    if (rc != EOK) fprintf(stderr, "%s: priority %d not set: %s\n", who, priority, strerror(rc));
}

/* (Re)create the periodic timer. The pulse priority is what the loop runs at. */
static inline void sr_arm(sr_loop_t *l, int priority)
{
    if (l->armed) timer_delete(l->timer);
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, l->coid, priority, SR_PULSE_TICK, 0);
    if (timer_create(CLOCK_MONOTONIC, &ev, &l->timer) == -1) { perror("timer_create"); exit(1); }

    l->release = sr_now_ns() + l->period;
    struct itimerspec its;
    its.it_value.tv_sec = (time_t)(l->release / 1000000000ULL);
    its.it_value.tv_nsec = (long)(l->release % 1000000000ULL);
    its.it_interval.tv_sec = 0;
    its.it_interval.tv_nsec = (long)l->period;
    if (timer_settime(l->timer, TIMER_ABSTIME, &its, NULL) == -1) { perror("timer_settime"); exit(1); }
    l->armed = 1;
}

static inline void sr_start(sr_loop_t *l, const char *name, int priority, uint64_t period_ns)
{
    memset(l, 0, sizeof *l);
    l->period = period_ns;
    sr_set_priority(name, priority, SCHED_FIFO);

    name_attach_t *att = name_attach(NULL, name, 0);
    if (att == NULL) { perror("name_attach (run as root, and only once)"); exit(1); }
    l->chid = att->chid;
    l->coid = ConnectAttach(0, 0, att->chid, _NTO_SIDE_CHANNEL, 0);
    if (l->coid == -1) { perror("ConnectAttach"); exit(1); }

    sr_arm(l, priority);
    printf("%s: ready, priority %d, %llu Hz\n", name, priority, 1000000000ULL / period_ns);
    fflush(stdout);
}
#endif
