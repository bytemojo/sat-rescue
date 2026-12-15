/* A scripted pilot flies every level through the real sensor, filter and guard code. */
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "wire.h"

static int fly(int level, int isolate_valve, int *alarm_at, int *guard_hits, float *fuel)
{
    sr_world_t w; sr_flight_t f;
    sr_world_reset(&w, level); sr_flight_reset(&f);
    float u[3] = { 0, 0, 0 };
    uint32_t alarms = 0;
    *alarm_at = 0; *guard_hits = 0;

    for (int k = 0; k < 50 * 400 && w.outcome == SR_FLYING; k++) {
        sr_sensor_t s;
        sr_world_sense(&w, &s);
        sr_pilot_t c = { {0,0,0}, 0, level };
        if (f.ready) {
            float off = hypotf(f.p[0], f.p[2]);
            float goal_y = off > 0.5f && f.p[1] > -14.0f ? -10.0f : SR_PORT_Y;
            if (off > 1.5f && f.p[1] > -25.0f) goal_y = -20.0f;
            float want[3] = { -0.15f * f.p[0], 0.06f * (goal_y - f.p[1]), -0.15f * f.p[2] };
            if (want[1] > 0.9f) want[1] = 0.9f;
            if (goal_y == SR_PORT_Y && f.p[1] > -8.0f) want[1] = 0.14f;
            for (int i = 0; i < 3; i++) {
                float x = 8.0f * (want[i] - f.v[i]) - f.d[i] / SR_THRUST;
                c.u[i] = x > 1 ? 1 : (x < -1 ? -1 : x);
            }
        }
        if (isolate_valve && (alarms & SR_ALARM_THRUSTER)) c.flags |= SR_CMD_ISOLATE;
        alarms = sr_flight_step(&f, &s, &c, u, 0.02f);
        if (alarms & SR_ALARM_GUARD) (*guard_hits)++;
        if ((alarms & SR_ALARM_THRUSTER) && !*alarm_at) *alarm_at = (int)w.t;
        int iso = (c.flags & SR_CMD_ISOLATE) != 0;
        sr_world_step(&w, u, iso, 0.01f);
        sr_world_step(&w, u, iso, 0.01f);
    }
    *fuel = w.fuel;
    printf("level %d: outcome %d after %.0f s, fuel %.0f%%, thruster alarm at %d s, guard %d, rejected %u\n",
           level, w.outcome, w.t, w.fuel, *alarm_at, *guard_hits, (unsigned)f.rejected);
    return w.outcome;
}

int main(void)
{
    int alarm, guard; float fuel;
    assert(fly(1, 1, &alarm, &guard, &fuel) == SR_DOCKED && !alarm);
    assert(fly(2, 1, &alarm, &guard, &fuel) == SR_DOCKED && !alarm);   /* no false alarm */
    assert(fly(3, 1, &alarm, &guard, &fuel) == SR_DOCKED && alarm >= 12 && alarm < 20);

    /* guard stops a pilot who holds full forward thrust straight at the port */
    sr_world_t w; sr_flight_t f; sr_world_reset(&w, 1); sr_flight_reset(&f);
    w.p[0] = 0; w.p[2] = 0;
    float u[3] = { 0, 0, 0 }, worst = 0;
    for (int k = 0; k < 50 * 120 && w.outcome == SR_FLYING; k++) {
        sr_sensor_t s; sr_world_sense(&w, &s);
        sr_pilot_t c = { {0,1,0}, 0, 1 };
        sr_flight_step(&f, &s, &c, u, 0.02f);
        sr_world_step(&w, u, 0, 0.01f); sr_world_step(&w, u, 0, 0.01f);
        if (w.v[1] > worst) worst = w.v[1];
    }
    printf("full-thrust pilot: outcome %d, final speed %.2f, top %.2f\n", w.outcome, w.v[1], worst);
    assert(w.outcome != SR_CRASHED);

    /* a fast final approach: the guard slows it; with assist off it hits the port */
    for (int off = 0; off <= 1; off++) {
        sr_world_reset(&w, 1); sr_flight_reset(&f);
        w.p[0] = 0; w.p[1] = -20; w.p[2] = 0; w.v[1] = 1.5f;
        float fastest_near = 0;
        for (int k = 0; k < 50 * 120 && w.outcome == SR_FLYING; k++) {
            sr_sensor_t s; sr_world_sense(&w, &s);
            sr_pilot_t c = { {0,0,0}, off ? SR_CMD_NOASSIST : 0, 1 };
            sr_flight_step(&f, &s, &c, u, 0.02f);
            sr_world_step(&w, u, 0, 0.01f); sr_world_step(&w, u, 0, 0.01f);
            if (w.p[1] > -5.0f && w.v[1] > fastest_near) fastest_near = w.v[1];
        }
        printf("fast approach, assist %s: outcome %d, speed near port %.2f\n", off ? "off" : "on", w.outcome, fastest_near);
        if (off) assert(w.outcome == SR_CRASHED); else assert(w.outcome != SR_CRASHED);
    }

    /* the autopilot alone docks on every difficulty, with no pilot input */
    for (int level = 1; level <= 3; level++) {
        sr_world_reset(&w, level); sr_flight_reset(&f);
        uint32_t al = 0;
        for (int k = 0; k < 50 * 400 && w.outcome == SR_FLYING; k++) {
            sr_sensor_t s; sr_world_sense(&w, &s);
            sr_pilot_t c = { {0,0,0}, SR_CMD_AUTO, level };
            al = sr_flight_step(&f, &s, &c, u, 0.02f);
            assert(al & SR_ALARM_AUTO);
            int iso = (al & SR_ALARM_THRUSTER) != 0;
            sr_world_step(&w, u, iso, 0.01f); sr_world_step(&w, u, iso, 0.01f);
        }
        printf("autopilot level %d: outcome %d after %.0f s, fuel %.0f%%\n", level, w.outcome, w.t, w.fuel);
        assert(w.outcome == SR_DOCKED);
    }

    /* service job: deorbit burn after docking */
    {
        sr_job_t j; sr_job_reset(&j);
        assert(sr_job_step(&j, 0, SR_CMD_JOB, 80.0f, 0.02f) == SR_JOB_NONE);       /* not docked: nothing */
        assert(sr_job_step(&j, 1, 0, 80.0f, 0.02f) == SR_JOB_READY);               /* docked, waiting     */
        assert(sr_job_step(&j, 1, SR_CMD_JOB, 80.0f, 0.02f) == SR_JOB_BURN);
        for (int k = 0; k < 500; k++) sr_job_step(&j, 1, SR_CMD_JOB, 80.0f, 0.02f);  /* 10 s of burn */
        float half = sr_job_progress(&j);
        assert(half > 0.24f && half < 0.27f);
        assert(sr_job_step(&j, 1, 0, 80.0f, 0.02f) == SR_JOB_READY);                /* pause keeps progress */
        assert(sr_job_progress(&j) == half);
        int steps = 0;
        while (sr_job_step(&j, 1, SR_CMD_JOB, 80.0f, 0.02f) == SR_JOB_BURN && steps++ < 5000) {}
        assert(j.phase == SR_JOB_DONE && sr_job_progress(&j) == 1.0f);
        assert(j.fuel_used > 23.0f && j.fuel_used < 25.0f);                         /* about 24 % fuel */
        assert(sr_job_step(&j, 1, SR_CMD_JOB, 80.0f, 0.02f) == SR_JOB_DONE);        /* stays done */
        assert(sr_job_step(&j, 0, 0, 80.0f, 0.02f) == SR_JOB_NONE && j.dv == 0.0f); /* new approach resets */
        sr_job_reset(&j);
        for (int k = 0; k < 5000 && j.phase != SR_JOB_FAILED; k++) sr_job_step(&j, 1, SR_CMD_JOB, 10.0f, 0.02f);
        assert(j.phase == SR_JOB_FAILED && j.fuel_used <= 10.0f);                   /* ran out of fuel */
        printf("job: done after %.0f s using %.0f %% fuel\n", SR_JOB_DV / SR_JOB_ACC, SR_JOB_DV / SR_JOB_ACC * SR_JOB_FUEL_RATE);
        sr_state_msg_t sm; memset(&sm, 0, sizeof sm); sm.job_phase = SR_JOB_BURN; sm.job_progress = 0.5f;
        char out[2048]; sr_format_state(out, sizeof out, &sm, "mock", 0);
        assert(strstr(out, "\"job\":2,\"job_progress\":0.500"));
    }

    assert(!sr_pilot_valid(&(sr_pilot_t){ {NAN,0,0}, 0, 1 }));
    assert(!sr_pilot_valid(&(sr_pilot_t){ {0,0,0}, 0, 9 }));
    sr_pilot_msg_t m;
    assert(sr_parse_pilot("P 3 0 1 -1 1 2", &m) == 0 && m.pilot.level == 2);
    sr_chaos_msg_t x;
    assert(sr_parse_chaos("X 2", &x) == 0 && x.action == SR_CHAOS_STRESS_ON);
    for (unsigned a = 4; a <= 7; a++) { char l[8]; snprintf(l, sizeof l, "X %u", a); assert(sr_parse_chaos(l, &x) == 0 && x.action == a); }
    assert(sr_parse_chaos("X 17", &x) == 0);
    assert(sr_parse_chaos("X 18", &x) == -1 && sr_parse_chaos("X 0", &x) == -1);

    /* judge fault: corrupt the sensor on demand, at the clean level; flight must reject it and still dock */
    {
        sr_world_reset(&w, 1); sr_flight_reset(&f);
        int upset_ticks = 0, injected = 0;
        for (int k = 0; k < 50 * 400 && w.outcome == SR_FLYING; k++) {
            if (!injected && w.t > 30.0f) { sr_world_inject_upset(&w, SR_UPSET_TICKS); injected = 1; }
            sr_sensor_t s; uint32_t fl = sr_world_sense(&w, &s);
            if (fl & SR_FAULT_UPSET) upset_ticks++;
            sr_pilot_t c = { {0,0,0}, SR_CMD_AUTO, 1 };
            uint32_t al = sr_flight_step(&f, &s, &c, u, 0.02f);
            int iso = (al & SR_ALARM_THRUSTER) != 0;
            sr_world_step(&w, u, iso, 0.01f); sr_world_step(&w, u, iso, 0.01f);
        }
        printf("injected sensor corruption: %d corrupted readings, %u rejected, outcome %d\n", upset_ticks, (unsigned)f.rejected, w.outcome);
        assert(upset_ticks == SR_UPSET_TICKS && f.rejected >= 60 && w.outcome == SR_DOCKED);
    }

    /* held test parameters are strict and clamped */
    assert(sr_cfg_clamp("hog_count", 0) == 1);
    assert(sr_cfg_clamp("hog_count", 100) == 32);
    assert(sr_cfg_clamp("sensor_noise_pct", 150) == 100);
    assert(sr_cfg_clamp("unknown", 12) == 0);
    sr_cfg_msg_t cfg;
    assert(sr_parse_cfg("CFG hog_count 5", &cfg) == 0 && cfg.value == 5);
    assert(sr_parse_cfg("CFG hog_count -1", &cfg) == -1);
    assert(sr_parse_cfg("CFG unknown 5", &cfg) == -1);

    /* repair state machine completes in QNX core logic */
    {
        sr_repair_t r; sr_repair_reset(&r);
        assert(sr_repair_step(&r, 0, 0, 0.02f) == SR_REPAIR_NONE);
        assert(sr_repair_step(&r, 1, 0, 0.02f) == SR_REPAIR_READY);
        sr_repair_step(&r, 1, SR_CMD_REPAIR_AUTO, 1.0f);
        assert(r.phase >= SR_REPAIR_DIAGNOSE);
        for (int k = 0; k < 100 && r.phase != SR_REPAIR_DONE; k++) sr_repair_step(&r, 1, SR_CMD_REPAIR_AUTO, 1.0f);
        assert(r.phase == SR_REPAIR_DONE && sr_repair_progress(&r) == 1.0f);
    }

    uint64_t release = 1000; uint32_t misses = 0;
    assert(sr_tick_begin(1001, &release, 20, &misses) && misses == 0);
    assert(sr_tick_begin(1065, &release, 20, &misses) && misses == 3 && release == 1060);
    assert(!sr_tick_begin(1066, &(uint64_t){ 1080 }, 20, &misses));   /* stale queued tick */
    puts("all tests passed");
    return 0;
}
