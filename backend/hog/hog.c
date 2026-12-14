/* hog <priority> <seconds> - burns CPU for a bounded time, then exits. */
#include "rt.h"

int main(int argc, char **argv)
{
    int priority = argc > 1 ? atoi(argv[1]) : 10;
    int seconds = argc > 2 ? atoi(argv[2]) : 20;
    if (priority < 1 || priority > 20) priority = 10;
    if (seconds < 1 || seconds > 30) seconds = 20;
    sr_set_priority("hog", priority, SCHED_RR);

    volatile unsigned spin = 0;
    uint64_t end = sr_now_ns() + (uint64_t)seconds * 1000000000ULL;
    while (sr_now_ns() < end)
        for (int i = 0; i < 10000; i++) spin++;
    return 0;
}
