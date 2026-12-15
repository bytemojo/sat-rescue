/*
 * supervisor - starts the camera and the flight computer, restarts either when it dies,
 * and runs the chaos actions. They are real: the camera or flight process is killed with
 * SIGKILL, and overload is real CPU-bound processes that stop by themselves.
 * QNX/POSIX APIs: posix_spawn, waitpid, kill, MsgReceive, MsgReply.
 */
#include <signal.h>
#include <spawn.h>
#include <unistd.h>
#include <sys/wait.h>
#include "rt.h"
#include "protocol.h"

#define TICK_NS          100000000ULL
#define RESTART_DELAY_NS 1500000000ULL   /* deliberate, so the outage is visible */
#define MAX_HOGS         32

extern char **environ;
static pid_t hogs[MAX_HOGS];
static uint32_t cfg_hog_count = 8, cfg_overload_seconds = 20;
static uint32_t cfg_camera_restart_ms = 1500, cfg_flight_restart_ms = 1000;

static pid_t launch(char *path, char *arg1, char *arg2)
{
    char *argv[] = { path, arg1, arg2, NULL };
    pid_t pid;
    int rc = posix_spawn(&pid, path, NULL, NULL, argv, environ);
    if (rc != EOK) { fprintf(stderr, "supervisor: cannot start %s: %s\n", path, strerror(rc)); return -1; }
    return pid;
}

static uint32_t live_hogs(void)
{
    uint32_t n = 0;
    for (int i = 0; i < MAX_HOGS; i++) if (hogs[i] > 0) n++;
    return n;
}

int main(void)
{
    sr_loop_t loop;
    sr_start(&loop, SR_SUPER_NAME, SR_PRIO_SUPER, TICK_NS);

    static char camera_path[] = "./camera", flight_path[] = "./flight", hog_path[] = "./hog";
    pid_t camera = launch(camera_path, NULL, NULL);
    pid_t flight = launch(flight_path, NULL, NULL);      /* world must already be running */
    uint64_t restart_at = 0, flight_restart_at = 0;
    int camera_enabled = 1;

    for (;;) {
        union { struct _pulse pulse; uint16_t type; sr_chaos_msg_t chaos; sr_cfg_msg_t cfg; } msg;
        struct _msg_info info;
        rcvid_t rcvid = MsgReceive(loop.chid, &msg, sizeof msg, &info);
        if (rcvid == -1) { perror("supervisor: MsgReceive"); continue; }

        if (rcvid == 0) {
            if (msg.pulse.code == _PULSE_CODE_DISCONNECT) ConnectDetach(msg.pulse.scoid);
            if (msg.pulse.code != SR_PULSE_TICK) continue;

            pid_t dead;
            int status;
            while ((dead = waitpid(-1, &status, WNOHANG)) > 0) {
                if (dead == camera) {
                    printf("supervisor: camera pid %d ended, restarting\n", (int)dead);
                    camera = -1;
                    if (camera_enabled) restart_at = sr_now_ns() + (uint64_t)cfg_camera_restart_ms * 1000000ULL;
                }
                if (dead == flight) {
                    printf("supervisor: flight pid %d ended, restarting\n", (int)dead);
                    flight = -1;
                    flight_restart_at = sr_now_ns() + (uint64_t)cfg_flight_restart_ms * 1000000ULL;
                }
                for (int i = 0; i < MAX_HOGS; i++) if (hogs[i] == dead) hogs[i] = 0;
            }
            if (flight == -1 && sr_now_ns() >= flight_restart_at) {
                flight = launch(flight_path, NULL, NULL);
                if (flight == -1) flight_restart_at = sr_now_ns() + (uint64_t)cfg_flight_restart_ms * 1000000ULL;
            }
            if (camera_enabled && camera == -1 && sr_now_ns() >= restart_at) {
                camera = launch(camera_path, NULL, NULL);
                if (camera == -1) restart_at = sr_now_ns() + (uint64_t)cfg_camera_restart_ms * 1000000ULL;
            }
            continue;
        }
        if (msg.type == _IO_CONNECT) { MsgReply(rcvid, EOK, NULL, 0); continue; }
        if (msg.type == SR_MSG_CFG && (size_t)info.msglen >= sizeof msg.cfg) {
            if (!strcmp(msg.cfg.key, "hog_count")) cfg_hog_count = msg.cfg.value;
            else if (!strcmp(msg.cfg.key, "overload_seconds")) cfg_overload_seconds = msg.cfg.value;
            else if (!strcmp(msg.cfg.key, "camera_restart_ms")) cfg_camera_restart_ms = msg.cfg.value;
            else if (!strcmp(msg.cfg.key, "flight_restart_ms")) cfg_flight_restart_ms = msg.cfg.value;
            sr_cfg_t ack;
            memset(&ack, 0, sizeof ack);
            ack.hog_count = cfg_hog_count;
            ack.overload_seconds = cfg_overload_seconds;
            ack.camera_restart_ms = cfg_camera_restart_ms;
            ack.flight_restart_ms = cfg_flight_restart_ms;
            MsgReply(rcvid, EOK, &ack, sizeof ack);
            continue;
        }
        if (msg.type != SR_MSG_CHAOS || (size_t)info.msglen < sizeof msg.chaos) { MsgError(rcvid, ENOSYS); continue; }

        sr_chaos_reply_t rep = { msg.chaos.action, 0, 0, 0 };
        if (msg.chaos.action == SR_CHAOS_KILL_CAMERA) {
            if (camera > 0 && kill(camera, SIGKILL) == 0) rep.ok = 1;
        } else if (msg.chaos.action == SR_CHAOS_CAMERA_OFF) {
            camera_enabled = 0;
            if (camera > 0) { if (kill(camera, SIGKILL) == 0) rep.ok = 1; }
            else rep.ok = 1;
        } else if (msg.chaos.action == SR_CHAOS_CAMERA_ON) {
            camera_enabled = 1;
            if (camera > 0) rep.ok = 1;
            else {
                camera = launch(camera_path, NULL, NULL);
                rep.ok = camera > 0;
            }
        } else if (msg.chaos.action == SR_CHAOS_KILL_FLIGHT) {
            if (flight > 0 && kill(flight, SIGKILL) == 0) rep.ok = 1;
        } else if (msg.chaos.action == SR_CHAOS_STRESS_ON && live_hogs() == 0) {
            char prio[8], secs[8];
            snprintf(prio, sizeof prio, "%d", SR_HOG_PRIORITY);
            snprintf(secs, sizeof secs, "%u", cfg_overload_seconds);
            long want = cfg_hog_count;
            if (want < 8) want = 8;
            if (want < 8) want = 8;
            if (want > MAX_HOGS) want = MAX_HOGS;
            for (long i = 0; i < want; i++) hogs[i] = launch(hog_path, prio, secs);
            rep.ok = live_hogs() > 0;
        } else if (msg.chaos.action == SR_CHAOS_STRESS_OFF) {
            for (int i = 0; i < MAX_HOGS; i++) if (hogs[i] > 0) kill(hogs[i], SIGKILL);
            rep.ok = 1;
        } else if (msg.chaos.action == SR_CHAOS_OVERLOAD_ON) {
            if (live_hogs() == 0) {
                char prio[8], secs[16];
                snprintf(prio, sizeof prio, "%d", SR_HOG_PRIORITY);
                snprintf(secs, sizeof secs, "%u", cfg_overload_seconds);
                long want = cfg_hog_count;
                if (want < 8) want = 8;
                if (want > MAX_HOGS) want = MAX_HOGS;
                for (long i = 0; i < want; i++) hogs[i] = launch(hog_path, prio, secs);
            }
            rep.ok = live_hogs() > 0;
        } else if (msg.chaos.action == SR_CHAOS_OVERLOAD_OFF) {
            for (int i = 0; i < MAX_HOGS; i++) if (hogs[i] > 0) { kill(hogs[i], SIGKILL); hogs[i] = 0; }
            rep.ok = 1;
        }
        rep.hogs = live_hogs();
        MsgReply(rcvid, EOK, &rep, sizeof rep);
    }
}
