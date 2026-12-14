/* camera - deliberately non-critical payload. Sends a heartbeat pulse per frame.
 * QNX APIs: name_open, MsgSendPulse, name_close. */
#include <unistd.h>
#include "rt.h"
#include "protocol.h"

int main(void)
{
    sr_set_priority("camera", SR_PRIO_CAMERA, SCHED_RR);
    int flight = -1, frame = 0;
    for (;;) {
        if (flight == -1) flight = name_open(SR_FLIGHT_NAME, 0);
        if (flight != -1 && MsgSendPulse(flight, -1, SR_PULSE_CAMERA, ++frame) == -1) {
            name_close(flight);
            flight = -1;
        }
        usleep(100000);                       /* 10 frames per second */
    }
}
