#include "wire.h"
#include <stdio.h>
#include <string.h>

/* "P <seq> <up> <forward> <right> <flags> <level>" */
int sr_parse_pilot(const char *line, sr_pilot_msg_t *out)
{
    unsigned seq, flags;
    int level;
    float a, b, c;

    if (sscanf(line, "P %u %f %f %f %u %d", &seq, &a, &b, &c, &flags, &level) != 6) return -1;
    memset(out, 0, sizeof *out);
    out->type = SR_MSG_PILOT;
    out->seq = seq;
    out->pilot.u[0] = a; out->pilot.u[1] = b; out->pilot.u[2] = c;
    out->pilot.flags = flags;
    out->pilot.level = level;
    return 0;
}

int sr_parse_chaos(const char *line, sr_chaos_msg_t *out)
{
    unsigned a;
    if (sscanf(line, "X %u", &a) != 1 || a < SR_CHAOS_KILL_CAMERA || a > SR_CHAOS_STRESS_OFF) return -1;
    out->type = SR_MSG_CHAOS;
    out->action = (uint16_t)a;
    return 0;
}

int sr_format_state(char *buf, size_t n, const sr_state_msg_t *s, const char *source, double ipc_us)
{
    return snprintf(buf, n,
        "{\"source\":\"%s\",\"seq\":%u,\"alarms\":%u,\"faults\":%u,\"rejected\":%u,"
        "\"p\":[%.3f,%.3f,%.3f],\"v\":[%.3f,%.3f,%.3f],\"u\":[%.2f,%.2f,%.2f],"
        "\"est\":[%.3f,%.3f,%.3f],\"sensed\":[%.3f,%.3f,%.3f],"
        "\"fuel\":%.1f,\"t\":%.1f,\"outcome\":%d,\"level\":%d,\"priority\":%d,"
        "\"exec_us\":%u,\"jitter_us\":%u,\"jitter_max_us\":%u,\"misses\":%u,"
        "\"camera_ok\":%u,\"camera_frames\":%u,\"camera_crashes\":%u,\"camera_down_ms\":%u,\"flat\":%u,"
        "\"world_ipc_us\":%.1f,\"ipc_us\":%.1f}\n",
        source, (unsigned)s->seq, (unsigned)s->alarms, (unsigned)s->faults, (unsigned)s->rejected_readings,
        s->p[0], s->p[1], s->p[2], s->v[0], s->v[1], s->v[2], s->u[0], s->u[1], s->u[2],
        s->est_p[0], s->est_p[1], s->est_p[2], s->sensed_p[0], s->sensed_p[1], s->sensed_p[2],
        s->fuel, s->t, (int)s->outcome, (int)s->level, (int)s->priority,
        (unsigned)s->exec_us, (unsigned)s->jitter_us, (unsigned)s->jitter_max_us,
        (unsigned)s->deadline_misses,
        (unsigned)s->camera_ok, (unsigned)s->camera_frames, (unsigned)s->camera_crashes,
        (unsigned)s->camera_down_ms, (unsigned)s->flat, s->world_ipc_us, ipc_us);
}
