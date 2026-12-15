/* Message contracts. bridge -> flight -> world (one direction, so no deadlock). */
#ifndef SR_PROTOCOL_H
#define SR_PROTOCOL_H
#include "core.h"

#define SR_WORLD_NAME  "satrescue/world"
#define SR_FLIGHT_NAME "satrescue/flight"
#define SR_MSG_EXCHANGE 0x0201          /* flight -> world  */
#define SR_MSG_PILOT    0x0202          /* bridge -> flight */
#define SR_MSG_CHAOS    0x0203          /* bridge -> supervisor */
#define SR_MSG_QUERY    0x0204          /* status -> flight, read only */
#define SR_SUPER_NAME   "satrescue/supervisor"
#define SR_PULSE_CAMERA (_PULSE_CODE_MINAVAIL + 2)   /* camera heartbeat */

#define SR_CHAOS_KILL_CAMERA 1
#define SR_CHAOS_STRESS_ON   2
#define SR_CHAOS_STRESS_OFF  3
#define SR_STRESS_SECONDS    20
#define SR_HOG_PRIORITY      10

#define SR_PRIO_WORLD  45
#define SR_PRIO_FLIGHT 40
#define SR_PRIO_SUPER  30
#define SR_PRIO_BRIDGE 21
#define SR_PRIO_CAMERA 10
#define SR_WORLD_PERIOD_NS  10000000ULL /* 100 Hz */
#define SR_FLIGHT_PERIOD_NS 20000000ULL /*  50 Hz */
#define SR_PILOT_TIMEOUT_NS 300000000ULL

typedef struct {
    uint16_t type, reserved;
    float    u[3];
    int32_t  level;
    uint32_t isolate, restart;
} sr_exchange_msg_t;

typedef struct {
    sr_sensor_t sensor;                 /* what flight may use           */
    float    truth_p[3], truth_v[3];    /* for drawing only              */
    float    fuel, t;
    uint32_t faults;
    int32_t  outcome, level;
    uint32_t stuck_closed, epoch;       /* epoch changes on every restart */
} sr_world_reply_t;

typedef struct {
    uint16_t   type, reserved;
    uint32_t   seq;
    sr_pilot_t pilot;
} sr_pilot_msg_t;

typedef struct {
    uint32_t seq, alarms, faults, rejected_readings, bad_cmds;
    float    p[3], v[3], u[3];          /* truth position/velocity, fired thrust */
    float    est_p[3], sensed_p[3];
    float    fuel, t;
    int32_t  outcome, level, priority;
    uint32_t exec_us, jitter_us, jitter_max_us, deadline_misses;
    float    world_ipc_us;              /* measured flight -> world MsgSend */
    uint32_t camera_ok, camera_frames, camera_crashes, camera_down_ms, flat;
} sr_state_msg_t;

typedef struct { uint16_t type, reserved; } sr_query_msg_t;
typedef struct { uint16_t type, action; } sr_chaos_msg_t;
typedef struct { uint32_t action, ok, hogs; } sr_chaos_reply_t;
#endif
