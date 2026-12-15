/* Portable mission logic: plain C, no OS calls, so it can be tested off QNX.
 * Axes (relative to the broken satellite): x = up (away from Earth),
 * y = forward (direction of orbit), z = right. Metres and seconds. */
#ifndef SR_CORE_H
#define SR_CORE_H
#include <stdint.h>

#define SR_THRUST     0.15f     /* m/s^2 per axis                              */
#define SR_ORBIT_N    0.00565f  /* rad/s: low Earth orbit x5 so drift shows    */
#define SR_PORT_Y     (-3.0f)   /* docking port position                       */
#define SR_PANEL_HALF 9.0f      /* solar panel half span                       */

#define SR_CMD_HOLD    0x1u     /* stop relative motion                        */
#define SR_CMD_ISOLATE 0x2u     /* close the faulty thruster valve             */
#define SR_CMD_RESTART 0x4u
#define SR_CMD_FLAT    0x8u     /* overload experiment: give up priority      */
#define SR_CMD_NOASSIST 0x10u   /* pilot switched the collision guard off     */
#define SR_CMD_AUTO     0x20u   /* flight computer guides the robot itself    */

#define SR_CMD_JOB      0x40u   /* run the service job (deorbit burn) once docked */
#define SR_CMD_REPAIR_STEP 0x80u /* advance one repair phase */
#define SR_CMD_REPAIR_AUTO 0x100u /* run repair sequence autonomously */

#define SR_FAULT_NOISE   0x1u
#define SR_FAULT_STUCK   0x2u
#define SR_FAULT_UPSET   0x4u   /* radiation is corrupting this reading        */

#define SR_ALARM_THRUSTER 0x1u  /* flight computer detected unexplained thrust */
#define SR_ALARM_GUARD    0x2u  /* collision guard is overriding the pilot     */
#define SR_ALARM_NO_WORLD 0x4u
#define SR_ALARM_AUTO     0x8u  /* status: autopilot is flying               */
#define SR_ALARM_LINK     0x10u /* no pilot messages: flight computer is holding position */

enum { SR_FLYING = 0, SR_DOCKED, SR_CRASHED, SR_LOST };

typedef struct {                 /* the truth, known only to the world */
    float p[3], v[3], fuel, t, stuck_acc;
    int level, outcome, stuck_axis, stuck_closed;
    uint32_t rng, upset_left, sensor_fault_on, sensor_noise_pct;
} sr_world_t;

typedef struct {                 /* what the flight computer is allowed to see */
    float p[3], v[3];
} sr_sensor_t;

typedef struct {                 /* the flight computer's own estimate */
    float p[3], v[3], d[3];
    uint32_t rejected, bad_run, over_run;
    int ready, alarm_thruster;
} sr_flight_t;

typedef struct { float u[3]; uint32_t flags; int level; } sr_pilot_t;

typedef struct {
    uint32_t hog_count, overload_seconds, comms_drop_seconds, comms_delay_ms;
    uint32_t comms_loss_pct, sensor_noise_pct, camera_restart_ms, flight_restart_ms, deadline_budget_us;
} sr_cfg_t;

uint32_t sr_cfg_clamp(const char *key, uint32_t value);

/* Service job after docking. Contract 1 = deorbit: the docked pair burns retrograde until the
 * orbit has decayed. The world is frozen once docked, so the job keeps its own books
 * (delta-v and fuel); flight reports fuel as world fuel minus job fuel. */
#define SR_JOB_DV        3.0f    /* m/s of retrograde delta-v that deorbits the pair        */
#define SR_JOB_ACC       0.075f  /* m/s^2: the docked pair is heavier, so half the thrust   */
#define SR_JOB_FUEL_RATE 0.6f    /* fuel percent per second of burn (same as full thrust)   */
enum { SR_JOB_NONE = 0, SR_JOB_READY, SR_JOB_BURN, SR_JOB_DONE, SR_JOB_FAILED };
typedef struct { int phase; float dv, fuel_used; } sr_job_t;

enum { SR_REPAIR_NONE = 0, SR_REPAIR_READY, SR_REPAIR_DIAGNOSE, SR_REPAIR_UNLATCH,
       SR_REPAIR_EXTRACT, SR_REPAIR_INSERT, SR_REPAIR_LOCK, SR_REPAIR_VERIFY, SR_REPAIR_DONE, SR_REPAIR_FAILED };
typedef struct { int phase; float progress; uint32_t step_hold; } sr_repair_t;

/* Deadline bookkeeping for a periodic loop. Returns 0 for a stale queued tick.
 * Otherwise counts skipped periods as misses and moves *release onto this one. */
int      sr_tick_begin(uint64_t start, uint64_t *release, uint64_t period, uint32_t *misses);

int      sr_pilot_valid(const sr_pilot_t *c);
#define SR_UPSET_TICKS 75       /* judge-injected sensor corruption: 1.5 s of readings */
void     sr_world_reset(sr_world_t *w, int level);
void     sr_world_inject_upset(sr_world_t *w, int ticks);   /* corrupt the next readings, any level */
void     sr_world_set_sensor_fault(sr_world_t *w, uint32_t on);
void     sr_world_set_sensor_noise(sr_world_t *w, uint32_t pct);
void     sr_world_step(sr_world_t *w, const float u[3], int isolate, float dt);
uint32_t sr_world_sense(sr_world_t *w, sr_sensor_t *s);   /* returns SR_FAULT_* */
void     sr_flight_reset(sr_flight_t *f);
uint32_t sr_flight_step(sr_flight_t *f, const sr_sensor_t *s, const sr_pilot_t *c,
                        float u_out[3], float dt);        /* returns SR_ALARM_* */

void  sr_job_reset(sr_job_t *j);
/* docked: world outcome is DOCKED. flags: pilot flags (SR_CMD_JOB runs the burn, clearing it pauses).
 * world_fuel: fuel the world reports (percent). Returns the new phase. */
int   sr_job_step(sr_job_t *j, int docked, uint32_t flags, float world_fuel, float dt);
float sr_job_progress(const sr_job_t *j);                 /* 0..1 */
void  sr_repair_reset(sr_repair_t *r);
int   sr_repair_step(sr_repair_t *r, int docked, uint32_t flags, float dt);
float sr_repair_progress(const sr_repair_t *r);
#endif
