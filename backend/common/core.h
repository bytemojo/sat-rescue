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

#define SR_FAULT_NOISE   0x1u
#define SR_FAULT_STUCK   0x2u
#define SR_FAULT_UPSET   0x4u   /* radiation is corrupting this reading        */

#define SR_ALARM_THRUSTER 0x1u  /* flight computer detected unexplained thrust */
#define SR_ALARM_GUARD    0x2u  /* collision guard is overriding the pilot     */
#define SR_ALARM_NO_WORLD 0x4u
#define SR_ALARM_AUTO     0x8u  /* status: autopilot is flying               */

enum { SR_FLYING = 0, SR_DOCKED, SR_CRASHED, SR_LOST };

typedef struct {                 /* the truth, known only to the world */
    float p[3], v[3], fuel, t, stuck_acc;
    int level, outcome, stuck_axis, stuck_closed;
    uint32_t rng, upset_left;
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

/* Deadline bookkeeping for a periodic loop. Returns 0 for a stale queued tick.
 * Otherwise counts skipped periods as misses and moves *release onto this one. */
int      sr_tick_begin(uint64_t start, uint64_t *release, uint64_t period, uint32_t *misses);

int      sr_pilot_valid(const sr_pilot_t *c);
void     sr_world_reset(sr_world_t *w, int level);
void     sr_world_step(sr_world_t *w, const float u[3], int isolate, float dt);
uint32_t sr_world_sense(sr_world_t *w, sr_sensor_t *s);   /* returns SR_FAULT_* */
void     sr_flight_reset(sr_flight_t *f);
uint32_t sr_flight_step(sr_flight_t *f, const sr_sensor_t *s, const sr_pilot_t *c,
                        float u_out[3], float dt);        /* returns SR_ALARM_* */
#endif
