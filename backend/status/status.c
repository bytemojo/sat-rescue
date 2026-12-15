/*
 * status - a small QNX resource manager that serves live telemetry as a file.
 * Run "cat /dev/satrescue" on the QNX machine to read the flight computer's state.
 * It only asks questions: it cannot change the flight, and flight does not depend on it.
 * QNX APIs: dispatch_create, resmgr_attach, iofunc_func_init, iofunc_attr_init,
 *           iofunc_read_verify, dispatch_block, dispatch_handler, name_open, MsgSend, MsgReply.
 */
#include <fcntl.h>
#include <math.h>
#include <sys/stat.h>
#include "rt.h"
#include "protocol.h"
#include <sys/resmgr.h>

#define DEVICE    "/dev/satrescue"
#define PRIORITY  15

static resmgr_connect_funcs_t connect_funcs;
static resmgr_io_funcs_t io_funcs;
static iofunc_attr_t attr;

static char text[1024];              /* snapshot taken when a read starts */
static size_t text_len;

static void snapshot(void)
{
    static int flight = -1;
    sr_query_msg_t q = { SR_MSG_QUERY, 0 };
    sr_state_msg_t s;

    if (flight == -1) flight = name_open(SR_FLIGHT_NAME, 0);
    if (flight == -1 || MsgSend(flight, &q, sizeof q, &s, sizeof s) == -1) {
        if (flight != -1) { name_close(flight); flight = -1; }
        text_len = (size_t)snprintf(text, sizeof text, "flight computer: NOT ANSWERING\n");
        return;
    }
    static const char *outcome[] = { "flying", "docked", "crashed", "lost" };
    static const char *job_name[] = { "none", "ready (docked)", "burning", "DONE", "FAILED (no fuel)" };
    static const char *repair_name[] = { "none", "ready", "diagnose", "unlatch", "extract", "insert", "lock", "verify", "DONE", "FAILED" };
    float dy = s.est_p[1] - SR_PORT_Y;
    float range = sqrtf(s.est_p[0]*s.est_p[0] + dy*dy + s.est_p[2]*s.est_p[2]);
    text_len = (size_t)snprintf(text, sizeof text,
        "SAT RESCUE flight computer (live)\n"
        "mission           %s\n"
        "difficulty        %d\n"
        "autopilot         %s\n"
        "priority          %d%s\n"
        "deadline misses   %u\n"
        "max jitter        %u us\n"
        "range to port     %.1f m\n"
        "fuel              %.0f %%\n"
        "camera            %s (crashes %u, last down %u ms)\n"
        "rejected readings %u\n"
        "service job       %s %.0f %%\n"
        "repair job        %s %.0f %%\n"
        "test cfg          hogs=%u overload=%u s comms=%u s loss=%u%% delay=%u ms noise=%u%% camera_restart=%u ms flight_restart=%u ms\n"
        "held switches     link=%s autopilot=%s camera=%s sensor=%s overload=%s\n",
        s.outcome >= 0 && s.outcome <= 3 ? outcome[s.outcome] : "?",
        (int)s.level, s.alarms & SR_ALARM_AUTO ? "on" : "off",
        (int)s.priority, s.flat ? " (flat)" : " (protected)",
        (unsigned)s.deadline_misses, (unsigned)s.jitter_max_us, range, s.fuel,
        s.camera_ok ? "ok" : "DOWN", (unsigned)s.camera_crashes, (unsigned)s.camera_down_ms,
        (unsigned)s.rejected_readings,
        s.job_phase >= 0 && s.job_phase <= 4 ? job_name[s.job_phase] : "?", s.job_progress * 100.0f,
        s.repair_phase >= 0 && s.repair_phase <= 9 ? repair_name[s.repair_phase] : "?", s.repair_progress * 100.0f,
        (unsigned)s.cfg.hog_count, (unsigned)s.cfg.overload_seconds,
        (unsigned)s.cfg.comms_drop_seconds, (unsigned)s.cfg.comms_loss_pct,
        (unsigned)s.cfg.comms_delay_ms, (unsigned)s.cfg.sensor_noise_pct,
        (unsigned)s.cfg.camera_restart_ms, (unsigned)s.cfg.flight_restart_ms,
        s.link_up ? "on" : "off", s.autopilot_on ? "on" : "off", s.camera_on ? "on" : "off",
        s.sensor_fault_on ? "on" : "off", s.overload_on ? "on" : "off");
}

static int io_read(resmgr_context_t *ctp, io_read_t *msg, void *ocb0)
{
    iofunc_ocb_t *ocb = (iofunc_ocb_t *)ocb0;
    int rc = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (rc != EOK) return rc;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;

    if (ocb->offset == 0) snapshot();
    size_t off = (size_t)ocb->offset;
    size_t n = off < text_len ? text_len - off : 0;
    if (n > (size_t)msg->i.nbytes) n = (size_t)msg->i.nbytes;

    MsgReply(ctp->rcvid, (long)n, text + off, n);
    ocb->offset += n;
    return _RESMGR_NOREPLY;
}

int main(void)
{
    sr_set_priority("status", PRIORITY, SCHED_RR);

    dispatch_t *dpp = dispatch_create();
    if (dpp == NULL) { perror("status: dispatch_create"); return 1; }

    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 1;
    rattr.msg_max_size = 2048;

    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.read = io_read;
    iofunc_attr_init(&attr, S_IFCHR | 0444, NULL, NULL);

    if (resmgr_attach(dpp, &rattr, DEVICE, _FTYPE_ANY, 0, &connect_funcs, &io_funcs, &attr) == -1) {
        perror("status: resmgr_attach (run as root)");
        return 1;
    }
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    if (ctp == NULL) { perror("status: dispatch_context_alloc"); return 1; }
    printf("status: ready, cat " DEVICE "\n");
    fflush(stdout);

    for (;;) {
        ctp = dispatch_block(ctp);
        if (ctp == NULL) { perror("status: dispatch_block"); return 1; }
        dispatch_handler(ctp);
    }
}
