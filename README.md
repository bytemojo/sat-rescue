# Sat Rescue
Fly a robotic servicer to a broken satellite and dock with it. A ground test bench for
rehearsing docking faults, running on QNX 8.0. Category: Robotics & Medical.

    Browser <-WebSocket-> relay.js (host) <-TCP 9000-> bridge
                                                         | MsgSend
                                                       flight  (50 Hz: filter, fault detection, collision guard)
                                                         | MsgSend
                                                       world   (100 Hz: orbit motion, sensors, faults)

## Levels
1. Cadet: clean sensors.
2. Pilot: noisy sensors, which the flight computer filters.
3. Emergency: noise, radiation-corrupted readings, and a thruster stuck on (press F when detected).

## Build and run
QNX SDP 8.0, x86_64 virtual machine (VMware), `qcc -Vgcc_ntox86_64`.
In a Windows command prompt after `qnxsdp-env.bat`:

    build.bat
    scp -o MACs=hmac-sha2-256 bin\world bin\flight bin\bridge bin\supervisor bin\camera bin\hog bin\status start.sh stop.sh root@192.168.208.128:~/

SSH requires `-o MACs=hmac-sha2-256`. To avoid repeating the key/password prompt, add the Windows public key to `/root/.ssh/authorized_keys` on the VM.

Start in a persistent QNX terminal:

    ssh -o MACs=hmac-sha2-256 root@192.168.208.128
    cd ~
    slay -f -Q bridge vehicle_ctrl
    sh start.sh

Stop and redeploy later:

    sh stop.sh

Start the host relay in a second Windows terminal:

    cd /d C:\sat-rescue
    node host\relay.js 192.168.208.128

Open http://localhost:8080.

## Tutorial
[Keep a control loop alive on QNX 8.0](docs/codelab.md): heartbeats, death detection, restart and priority.

## Autopilot and views
- **T**: the flight process guides the robot to the port from its filtered estimate and closes a stuck thruster
  valve. Any thrust key takes control back. Autopilot docks are not saved as best times.
- **C**: follow, orbital, cockpit and inspection views. The two onboard views show no signal while the camera
  process is down.

## Telemetry as a file
`status` is a QNX resource manager. On the QNX machine run `cat /dev/satrescue` to read the flight
computer's live state. It is read only.

## Test bench

Master Control includes held QNX switches, strict test parameters, presets, and downloadable mission
telemetry. See [the test bench protocol](docs/test-bench.md). Browser exports and UI controls do not
replace QNX measurements.

## Master control
Press **M** (or the top-left button) to show or hide the judges' panel inside the game: live QNX numbers, fault
injection, raw flight data and sound. Labelled on/off switches (autopilot, protected flight priority, guide path, sound, raw data) and one-shot fault buttons, each tagged QNX or Browser. Click any panel title to fold it.
**H** cycles the screen view: **Full**, **Overlay** (game plus a slim stats strip) and **Game only** (nothing but the game; the corner button or H brings the panels back).
**N** mutes. **L** downloads the mission log (JSON; says which numbers are QNX and which are browser-computed). Sound effects are generated in the browser (no audio files).

## Chaos lab
- **K** kills the camera process. flight is told by the kernel (disconnect pulse); supervisor restarts it after a deliberate 1.5 s.
- **O** starts CPU-bound processes at priority 10 for 20 s.
- **P** switches flight between priority 40 (protected) and 10 (flat). Run O in each mode and compare the measured misses.

## QNX-specific APIs
| API | File |
|---|---|
| name_attach, ConnectAttach, SIGEV_PULSE_INIT, timer pulses, SCHED_FIFO priority | backend/common/rt.h |
| MsgReceive, MsgReply, MsgError | backend/world/world.c, backend/flight/flight.c |
| name_open, MsgSend | backend/flight/flight.c, backend/bridge/bridge.c |
| MsgSendPulse (heartbeat) | backend/camera/camera.c |
| _PULSE_CODE_DISCONNECT (death detection) | backend/flight/flight.c |
| posix_spawn, waitpid, kill (restart, chaos) | backend/supervisor/supervisor.c |
| resmgr_attach, iofunc_*, dispatch_* (/dev/satrescue) | backend/status/status.c |

## Simplifications
Motion uses the Clohessy-Wiltshire equations with the orbital rate multiplied by 5 so drift is visible.
No attitude (rotation) control yet. Faults are scripted. Docking limits are chosen for play.
The collision guard watches speed toward the port only. Not flight software.

three.js (MIT) is included in web/vendor with its licence.

Saira font (SIL OFL) is included in web/vendor with its licence.
