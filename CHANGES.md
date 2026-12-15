# Cumulative changes since the handoff zip (the whole project is in this zip; nothing else is needed)

## C5: deorbit job (contract 1)
core.c/h job state machine, flight.c runs it after docking, status.c prints it, hostsim mirrors it, B key and Service job box in the browser.
Patch: C5.patch.

## C7: judge fault injection
Four buttons in Master Control: drop comms (8 s), corrupt sensor readings, autopilot off, kill flight computer.
Files: backend/common/core.h, core.c, protocol.h, wire.c, backend/bridge/bridge.c, flight/flight.c, world/world.c, supervisor/supervisor.c,
start.sh, tests/hostsim.c, tests/test_core.c, web/game.js, web/index.html, TODO.md, HANDOFF.md.
Patch: C7.patch (on top of C5).

Tested on Linux only. NOT built or run on QNX. The supervisor now starts flight, so use the new start.sh.
On QNX: build.bat, copy all programs plus start.sh and stop.sh, `sh stop.sh`, `sh start.sh`, `cat /dev/satrescue`, press each button.

Without QNX:
  cc -Ibackend/common tests/hostsim.c backend/common/core.c backend/common/wire.c -lm -o hostsim
  ./hostsim &   then   node host/relay.js --test   and open http://localhost:8080
  Contracts > 1 Deorbit > Accept, press M for Master Control.
