# Codelab: keep a control loop alive on QNX 8.0

In about 30 minutes you will run a small fault-tolerant system, break it on purpose, and see why it survives.

You will learn to:
1. run a periodic loop from a timer pulse,
2. detect a dead process without polling for it,
3. restart it from a supervisor,
4. protect the important loop with priority, and measure the difference.

**You need:** QNX SDP 8.0, a QNX 8.0 x86_64 virtual machine, Node.js on the host, and this repository.

## Step 0: build and run
Follow **Build and run** in the [README](../README.md). You should end up with the game in a browser showing
`LIVE: QNX 8.0`.

The processes you will look at:

| Process | Priority | Job |
|---|---:|---|
| `world` | 45 | simulates physics and sensors, 100 Hz |
| `flight` | 40 | the control loop you must not lose, 50 Hz |
| `supervisor` | 30 | starts, kills and restarts other processes |
| `bridge` | 21 | talks to the browser |
| `camera` | 10 | not critical: allowed to die |

## Step 1: a periodic loop driven by pulses
`sr_start()` in `backend/common/rt.h` gives a process a name and a channel:

```c
name_attach_t *att = name_attach(NULL, name, 0);
l->chid = att->chid;
l->coid = ConnectAttach(0, 0, att->chid, _NTO_SIDE_CHANNEL, 0);
```

`sr_arm()` then asks a timer to send a pulse to that channel every period:

```c
struct sigevent ev;
SIGEV_PULSE_INIT(&ev, l->coid, priority, SR_PULSE_TICK, 0);
timer_create(CLOCK_MONOTONIC, &ev, &l->timer);
```

The loop has one blocking call, `MsgReceive()`. Timer ticks, messages from other processes and death notices
all arrive there, so the process needs no extra threads and no polling.

**Count your deadlines.** `sr_tick_begin()` in `backend/common/core.c` notices when whole periods were skipped
and counts each one as a miss. A loop that only counts the ticks it handled will look healthy while it is starving.

**Checkpoint:** in the game, *Priority* shows 40 and *Deadline misses* stays low.

## Step 2: a heartbeat that costs almost nothing
`camera` finds `flight` by name and sends a pulse ten times a second (`backend/camera/camera.c`):

```c
flight = name_open(SR_FLIGHT_NAME, 0);
MsgSendPulse(flight, -1, SR_PULSE_CAMERA, ++frame);
```

A pulse does not block the sender. If `flight` is slow, the camera is not stuck waiting for it, and `flight`
never waits for the camera.

## Step 3: learn about death from the kernel
When a client process dies, the server's channel receives `_PULSE_CODE_DISCONNECT`. In `backend/flight/flight.c`:

```c
if (msg.pulse.code == _PULSE_CODE_DISCONNECT) {
    if (msg.pulse.scoid == camera_scoid) {      /* camera process died */
        ...
    }
    ConnectDetach(msg.pulse.scoid);
}
```

Remember the `scoid` of the client when its heartbeat arrives, so you know *which* client went away.

Death is not the only failure. A process can hang while staying alive, so `flight` also marks the camera offline
if no heartbeat arrives for 500 ms. **Use both checks.**

**Checkpoint:** press **K**. The camera goes offline and you can keep flying.

## Step 4: restart it
`supervisor` owns the camera process. It starts it with `posix_spawn()`, notices its exit with
`waitpid(-1, &status, WNOHANG)` on a timer tick, and starts it again (`backend/supervisor/supervisor.c`).
The 1.5 second delay is deliberate, so you can see the outage.

**Checkpoint:** the camera returns. In our run it was down for 1516 ms, almost all of it the deliberate delay.

## Step 5: overload the CPU
Press **O**. `supervisor` starts 8 CPU-burning `hog` processes per processor (at most 32) at priority 10
with round-robin scheduling. They exit by themselves after 20 seconds.

`flight` runs at priority 40, so a ready flight tick preempts them.

## Step 6: take the protection away
Press **P**, then **O** again. `flight` drops to priority 10, the same as the hogs, and has to take turns:

```c
sr_set_priority("flight", st.priority, st.flat ? SCHED_RR : SCHED_FIFO);
sr_arm(&loop, st.priority);
```

**The trap to remember:** changing the thread priority is not enough. A thread that receives a pulse runs at the
priority *carried by the pulse*. That is why the timer is created again with the new priority.

## Results from our run

| Mode | Deadline misses in 20 s |
|---|---:|
| Protected (priority 40) | 2 |
| Flat (priority 10) | 912 |

At 50 Hz there are about 1000 deadlines in 20 seconds. This was one run in a virtual machine, so your numbers
will differ. Run it several times before you rely on them.

## Try next
- Raise `camera` above `flight` and predict what **K** and **O** will show before you try it.
- Change the heartbeat timeout and find the point where a loaded system raises false alarms.
- Add a second non-critical process and have the supervisor restart either one.

*Sat Rescue is a training game, not flight software.*
