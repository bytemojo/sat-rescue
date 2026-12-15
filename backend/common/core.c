#include "core.h"
#include <math.h>
#include <string.h>

static float clamp1(float v) { return v < -1.0f ? -1.0f : (v > 1.0f ? 1.0f : v); }
static float len3(const float a[3]) { return sqrtf(a[0]*a[0] + a[1]*a[1] + a[2]*a[2]); }

int sr_tick_begin(uint64_t start, uint64_t *release, uint64_t period, uint32_t *misses)
{
    if (start + period / 2 < *release) return 0;
    if (start >= *release + period) {
        uint64_t skipped = (start - *release) / period;
        *misses += (uint32_t)skipped;
        *release += skipped * period;
    }
    return 1;
}

/* Clohessy-Wiltshire equations: motion relative to a satellite in a circular orbit. */
static void orbit_acc(const float p[3], const float v[3], float a[3])
{
    const float n = SR_ORBIT_N;
    a[0] = 3.0f*n*n*p[0] + 2.0f*n*v[1];
    a[1] = -2.0f*n*v[0];
    a[2] = -n*n*p[2];
}

int sr_pilot_valid(const sr_pilot_t *c)
{
    for (int i = 0; i < 3; i++)
        if (!(c->u[i] >= -1.0f && c->u[i] <= 1.0f)) return 0;   /* NaN fails too */
    return c->level >= 1 && c->level <= 3;
}

uint32_t sr_cfg_clamp(const char *key, uint32_t value)
{
    if (!key) return 0;
    if (!strcmp(key, "hog_count")) return value < 1 ? 1 : (value > 32 ? 32 : value);
    if (!strcmp(key, "overload_seconds")) return value < 1 ? 1 : (value > 300 ? 300 : value);
    if (!strcmp(key, "comms_drop_seconds")) return value > 120 ? 120 : value;
    if (!strcmp(key, "comms_delay_ms")) return value > 2000 ? 2000 : value;
    if (!strcmp(key, "comms_loss_pct")) return value > 100 ? 100 : value;
    if (!strcmp(key, "sensor_noise_pct")) return value > 100 ? 100 : value;
    if (!strcmp(key, "camera_restart_ms")) return value > 30000 ? 30000 : value;
    if (!strcmp(key, "flight_restart_ms")) return value > 30000 ? 30000 : value;
    if (!strcmp(key, "deadline_budget_us")) return value < 100 ? 100 : (value > 100000 ? 100000 : value);
    return 0;
}

/* ---------------- the world (nature plus faults) ---------------- */

static float rnd(sr_world_t *w)                     /* -1..1, repeatable */
{
    w->rng ^= w->rng << 13; w->rng ^= w->rng >> 17; w->rng ^= w->rng << 5;
    return (float)(w->rng % 20001u) / 10000.0f - 1.0f;
}

void sr_world_reset(sr_world_t *w, int level)
{
    memset(w, 0, sizeof *w);
    w->level = level;
    w->p[0] = 9.0f; w->p[1] = -80.0f; w->p[2] = -11.0f;
    w->fuel = 100.0f;
    w->rng = 0x5A7E1117u + (uint32_t)level;
    w->stuck_axis = 2;                              /* pushes sideways */
    w->stuck_acc = 0.045f;
}

void sr_world_step(sr_world_t *w, const float u[3], int isolate, float dt)
{
    float a[3];
    if (w->outcome != SR_FLYING) return;
    w->t += dt;
    if (isolate && w->level == 3 && w->t > 12.0f) w->stuck_closed = 1;

    orbit_acc(w->p, w->v, a);
    for (int i = 0; i < 3; i++) {
        float t = w->fuel > 0.0f ? clamp1(u[i]) * SR_THRUST : 0.0f;
        w->fuel -= fabsf(t) * dt * 4.0f;
        a[i] += t;
    }
    if (w->fuel < 0.0f) w->fuel = 0.0f;
    if (w->level == 3 && w->t > 12.0f && !w->stuck_closed) a[w->stuck_axis] += w->stuck_acc;

    for (int i = 0; i < 3; i++) { w->v[i] += a[i] * dt; w->p[i] += w->v[i] * dt; }

    float dx = w->p[0], dy = w->p[1] - SR_PORT_Y, dz = w->p[2];
    float to_port = sqrtf(dx*dx + dy*dy + dz*dz);
    int panel = fabsf(w->p[0]) < 1.0f && fabsf(w->p[1]) < 1.0f && fabsf(w->p[2]) < SR_PANEL_HALF;

    if (to_port < 0.9f)                     w->outcome = len3(w->v) <= 0.3f ? SR_DOCKED : SR_CRASHED;
    else if (len3(w->p) < 2.6f || panel)    w->outcome = SR_CRASHED;
    else if (len3(w->p) > 250.0f)           w->outcome = SR_LOST;
}

void sr_world_inject_upset(sr_world_t *w, int ticks)
{
    if (ticks > (int)w->upset_left) w->upset_left = (uint32_t)ticks;
}

void sr_world_set_sensor_fault(sr_world_t *w, uint32_t on)
{
    w->sensor_fault_on = on ? 1u : 0u;
}

void sr_world_set_sensor_noise(sr_world_t *w, uint32_t pct)
{
    w->sensor_noise_pct = pct > 100u ? 100u : pct;
}

uint32_t sr_world_sense(sr_world_t *w, sr_sensor_t *s)
{
    uint32_t faults = 0;
    memcpy(s->p, w->p, sizeof s->p);
    memcpy(s->v, w->v, sizeof s->v);
    if (w->level >= 2 || w->sensor_noise_pct > 0) {
        faults |= SR_FAULT_NOISE;
        float scale = w->sensor_noise_pct > 0 ? (float)w->sensor_noise_pct / 100.0f : 1.0f;
        for (int i = 0; i < 3; i++) { s->p[i] += rnd(w) * 0.6f * scale; s->v[i] += rnd(w) * 0.06f * scale; }
    }
    if ((w->level == 3 || w->sensor_fault_on) && !w->upset_left && (w->rng % 300u) == 7u) w->upset_left = 15;
    if (w->upset_left) {                            /* radiation upset (random at level 3, or injected) */
        w->upset_left--;
        faults |= SR_FAULT_UPSET;
        s->p[0] += 40.0f; s->p[1] += 55.0f;
    }
    if (w->level == 3 && w->t > 12.0f && !w->stuck_closed) faults |= SR_FAULT_STUCK;
    return faults;
}

/* ---------------- the flight computer ---------------- */

void sr_flight_reset(sr_flight_t *f) { memset(f, 0, sizeof *f); }

/* Autopilot guidance, from the filtered estimate only (never the world's truth):
 * first line up behind the docking port, then close slowly along the port axis. */
static void guide(const sr_flight_t *f, float u_out[3])
{
    float off = sqrtf(f->p[0]*f->p[0] + f->p[2]*f->p[2]);
    float goal_y = off > 0.5f && f->p[1] > -14.0f ? -10.0f : SR_PORT_Y;
    if (off > 1.5f && f->p[1] > -25.0f) goal_y = -20.0f;

    float want[3] = { -0.15f * f->p[0], 0.06f * (goal_y - f->p[1]), -0.15f * f->p[2] };
    if (want[1] > 0.9f) want[1] = 0.9f;
    if (goal_y == SR_PORT_Y && f->p[1] > -8.0f) want[1] = 0.14f;

    float to[3] = { f->p[0], f->p[1] - SR_PORT_Y, f->p[2] };
    float limit = 0.8f * (0.18f + 0.03f * len3(to)), speed = len3(want);  /* stay under the guard */
    for (int i = 0; i < 3; i++) {
        if (speed > limit) want[i] *= limit / speed;
        u_out[i] = clamp1(8.0f * (want[i] - f->v[i]) - f->d[i] / SR_THRUST);
    }
}

uint32_t sr_flight_step(sr_flight_t *f, const sr_sensor_t *s, const sr_pilot_t *c,
                        float u_out[3], float dt)
{
    uint32_t alarms = 0;
    float a[3];

    if (!f->ready) {
        memcpy(f->p, s->p, sizeof f->p);
        memcpy(f->v, s->v, sizeof f->v);
        f->ready = 1;
    }

    /* 1. Reject impossible jumps, but never stay locked out for more than 2 s. */
    float r[3] = { s->p[0]-f->p[0], s->p[1]-f->p[1], s->p[2]-f->p[2] };
    int good = len3(r) < 5.0f || f->bad_run > 100;
    if (good) f->bad_run = 0; else { f->bad_run++; f->rejected++; }

    /* 2. Blend the reading into the estimate and learn any unexplained push (d). */
    if (good) {
        for (int i = 0; i < 3; i++) {
            float rv = s->v[i] - f->v[i];
            f->p[i] += 0.05f * r[i];
            f->v[i] += 0.04f * rv;
            f->d[i] += 0.012f * rv;
        }
    }

    float push = len3(f->d);
    f->over_run = push > 0.025f ? f->over_run + 1 : 0;
    if (f->over_run > 75) f->alarm_thruster = 1;
    if (push < 0.012f) f->alarm_thruster = 0;
    if (f->alarm_thruster) alarms |= SR_ALARM_THRUSTER;

    /* 3. Decide what to fire. */
    orbit_acc(f->p, f->v, a);
    for (int i = 0; i < 3; i++) u_out[i] = c->u[i];
    if (c->flags & SR_CMD_HOLD)
        for (int i = 0; i < 3; i++) u_out[i] = clamp1((-0.8f*f->v[i] - a[i] - f->d[i]) / SR_THRUST);

    if (c->flags & SR_CMD_AUTO) { guide(f, u_out); alarms |= SR_ALARM_AUTO; }

    /* 4. Collision guard: limit closing speed, tighter as the gap shrinks. */
    float to[3] = { f->p[0], f->p[1] - SR_PORT_Y, f->p[2] };
    float dist = len3(to);
    if ((!(c->flags & SR_CMD_NOASSIST) || (c->flags & SR_CMD_AUTO)) && dist > 0.1f && dist < 90.0f) {
        float closing = -(to[0]*f->v[0] + to[1]*f->v[1] + to[2]*f->v[2]) / dist;
        if (closing > 0.18f + 0.03f * dist) {
            alarms |= SR_ALARM_GUARD;
            for (int i = 0; i < 3; i++) u_out[i] = clamp1(to[i] / dist * 1.5f);
        }
    }

    /* 5. Predict forward using what we commanded. */
    for (int i = 0; i < 3; i++) {
        f->v[i] += (a[i] + u_out[i] * SR_THRUST + f->d[i]) * dt;
        f->p[i] += f->v[i] * dt;
    }
    return alarms;
}

/* ---------------- the service job (contract 1: deorbit) ---------------- */

void sr_job_reset(sr_job_t *j) { memset(j, 0, sizeof *j); }

int sr_job_step(sr_job_t *j, int docked, uint32_t flags, float world_fuel, float dt)
{
    if (!docked) { sr_job_reset(j); return j->phase; }     /* new approach: start the books again */
    if (j->phase == SR_JOB_NONE) j->phase = SR_JOB_READY;
    if (j->phase == SR_JOB_DONE || j->phase == SR_JOB_FAILED) return j->phase;

    if (!(flags & SR_CMD_JOB)) { j->phase = SR_JOB_READY; return j->phase; }   /* paused */

    j->phase = SR_JOB_BURN;
    j->dv += SR_JOB_ACC * dt;
    j->fuel_used += SR_JOB_FUEL_RATE * dt;
    if (world_fuel - j->fuel_used <= 0.0f) { j->fuel_used = world_fuel; j->phase = SR_JOB_FAILED; }
    else if (j->dv >= SR_JOB_DV)           { j->dv = SR_JOB_DV;         j->phase = SR_JOB_DONE; }
    return j->phase;
}

float sr_job_progress(const sr_job_t *j)
{
    float p = j->dv / SR_JOB_DV;
    return p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p);
}

void sr_repair_reset(sr_repair_t *r) { memset(r, 0, sizeof *r); r->phase = SR_REPAIR_NONE; }

int sr_repair_step(sr_repair_t *r, int docked, uint32_t flags, float dt)
{
    if (!docked) { sr_repair_reset(r); return r->phase; }
    if (r->phase == SR_REPAIR_NONE) r->phase = SR_REPAIR_READY;
    if (r->phase == SR_REPAIR_DONE || r->phase == SR_REPAIR_FAILED) return r->phase;

    int advance = (flags & SR_CMD_REPAIR_STEP) != 0;
    if (flags & SR_CMD_REPAIR_AUTO) {
        r->step_hold += dt;
        if (r->step_hold >= 0.75f) { r->step_hold = 0.0f; advance = 1; }
    }
    if (advance) {
        r->phase++;
        if (r->phase > SR_REPAIR_VERIFY) r->phase = SR_REPAIR_DONE;
    }
    r->progress = sr_repair_progress(r);
    return r->phase;
}

float sr_repair_progress(const sr_repair_t *r)
{
    if (r->phase <= SR_REPAIR_READY) return 0.0f;
    if (r->phase >= SR_REPAIR_DONE) return 1.0f;
    float p = ((float)(r->phase - SR_REPAIR_READY)) / 7.0f;
    return p < 0.0f ? 0.0f : (p > 1.0f ? 1.0f : p);
}
