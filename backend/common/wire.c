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
    if (sscanf(line, "X %u", &a) != 1 || a < SR_CHAOS_KILL_CAMERA || a > SR_CHAOS_AUTOPILOT_OFF_HELD) return -1;
    out->type = SR_MSG_CHAOS;
    out->action = (uint16_t)a;
    return 0;
}

int sr_parse_cfg(const char *line, sr_cfg_msg_t *out)
{
    char key[32];
    unsigned value;
    if (sscanf(line, "CFG %31s %u", key, &value) != 2) return -1;
    uint32_t clamped = sr_cfg_clamp(key, value);
    if (!strcmp(key, "hog_count") || !strcmp(key, "overload_seconds") ||
        !strcmp(key, "comms_drop_seconds") || !strcmp(key, "comms_delay_ms") ||
        !strcmp(key, "comms_loss_pct") || !strcmp(key, "sensor_noise_pct") ||
        !strcmp(key, "camera_restart_ms") || !strcmp(key, "flight_restart_ms") ||
        !strcmp(key, "deadline_budget_us")) {
        memset(out, 0, sizeof *out);
        out->type = SR_MSG_CFG;
        out->value = clamped;
        memcpy(out->key, key, strlen(key) + 1);
        return 0;
    }
    return -1;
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
        "\"world_ipc_us\":%.1f,\"ipc_us\":%.1f,\"job\":%d,\"job_progress\":%.3f,"
        "\"link_up\":%u,\"autopilot_on\":%u,\"camera_on\":%u,\"sensor_fault_on\":%u,\"overload_on\":%u,"
        "\"cfg\":{\"hog_count\":%u,\"overload_seconds\":%u,\"comms_drop_seconds\":%u,"
        "\"comms_delay_ms\":%u,\"comms_loss_pct\":%u,\"sensor_noise_pct\":%u,"
        "\"camera_restart_ms\":%u,\"flight_restart_ms\":%u,\"deadline_budget_us\":%u},"
        "\"repair_phase\":%d,\"repair_progress\":%.3f}\n",
        source, (unsigned)s->seq, (unsigned)s->alarms, (unsigned)s->faults, (unsigned)s->rejected_readings,
        s->p[0], s->p[1], s->p[2], s->v[0], s->v[1], s->v[2], s->u[0], s->u[1], s->u[2],
        s->est_p[0], s->est_p[1], s->est_p[2], s->sensed_p[0], s->sensed_p[1], s->sensed_p[2],
        s->fuel, s->t, (int)s->outcome, (int)s->level, (int)s->priority,
        (unsigned)s->exec_us, (unsigned)s->jitter_us, (unsigned)s->jitter_max_us,
        (unsigned)s->deadline_misses,
        (unsigned)s->camera_ok, (unsigned)s->camera_frames, (unsigned)s->camera_crashes,
        (unsigned)s->camera_down_ms, (unsigned)s->flat, s->world_ipc_us, ipc_us,
        (int)s->job_phase, s->job_progress,
        (unsigned)s->link_up, (unsigned)s->autopilot_on, (unsigned)s->camera_on,
        (unsigned)s->sensor_fault_on, (unsigned)s->overload_on,
        (unsigned)s->cfg.hog_count, (unsigned)s->cfg.overload_seconds,
        (unsigned)s->cfg.comms_drop_seconds, (unsigned)s->cfg.comms_delay_ms,
        (unsigned)s->cfg.comms_loss_pct, (unsigned)s->cfg.sensor_noise_pct,
        (unsigned)s->cfg.camera_restart_ms, (unsigned)s->cfg.flight_restart_ms,
        (unsigned)s->cfg.deadline_budget_us, (int)s->repair_phase, s->repair_progress);
}
