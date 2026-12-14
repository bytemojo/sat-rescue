# AI HANDOFF: Sat Rescue (QNX hackathon)

## 0. Instructions to the AI
- Do ONE chunk at a time. After each: update the status table below, zip the whole `sat-rescue` folder, give the user the zip, stop.
- Keep replies short to save credits. Don't rewrite working files.
- The user is not a QNX or command-line expert and often uses voice typing. Use plain words, one step at a time,
  exact copy-paste commands, and ask for a screenshot.
- Never claim something works unless tested. Never show or invent measurements that did not come from QNX.
- You probably cannot run QNX. The user builds and runs; you fix from their error text.

## 1. Facts
- Hackathon: https://qnx.devpost.com/ (rules: /rules). Deadline Tue 15 Dec 2026, 8:00 PM Lagos (2 PM EST). Submit by 3 PM Lagos.
- One project can win 1 overall + 1 bonus + 1 community prize. Targets: Robotics & Medical / Grand Prize, Best Use of QNX.
- Judging, equal weight: technical implementation, design, potential impact, innovation & AI creativity. Judges may judge from video alone.
- Required: public repo with open-source licence, build instructions, YouTube video UNDER 3 min showing it running on QNX.
- No third-party trademarks, copyrighted music or assets without permission. No ripped game models.
- Project must be new (2 Nov - 15 Dec 2026).

## 2. User's machine
Windows PC, QNX SDP 8.0 in %USERPROFILE%\qnx800, VMware Workstation. VM created in C:\qnxvm with
`mkqnximage --type=vmware --arch=x86_64`. Nested VT-x must be UNTICKED in VM settings. Login root/root.
VM IP was 192.168.208.128 (may change; `ifconfig` on the VM). scp/ssh need `-o MACs=hmac-sha2-256`.
Node.js installed. An earlier car version in C:\qnx-race built and ran LIVE on QNX, so the toolchain works.

## 3. Product
A repair robot flies to satellites and docks. Ground test bench for rehearsing docking faults. Not flight software.
    browser <-WS-> host/relay.js <-TCP 9000-> bridge -MsgSend-> flight(prio 40, 50 Hz) -MsgSend-> world(45, 100 Hz)
    bridge -MsgSend-> supervisor(30) -> spawns camera(10, heartbeat pulses to flight) and hog(10)
Axes in code: x up (from Earth), y forward along orbit, z right. Portable logic: backend/common/core.c.
Line protocol: "P seq up fwd right flags level" (flags 1 hold, 2 close valve, 4 restart, 8 flat priority), "X 1|2|3"
(kill camera, stress on, stress off). Replies are one JSON object per line.

## 4. Status
| Item | State |
|---|---|
| Docking, 3 levels, noise/radiation/stuck thruster, collision guard | unit tested on Linux |
| 3D view | tested in browser with test server (before chaos UI was added) |
| Satellite version on QNX | NEVER BUILT OR RUN. Do chunk A first |
| Camera kill/restart, overload experiment, supervisor, scripts | written; type-checked against stub headers only |
| Chaos UI, cute eye, auto next level | written; browser test was interrupted, NOT verified |
Linux tests: `gcc -std=gnu11 -Ibackend/common tests/test_core.c backend/common/core.c backend/common/wire.c -lm && ./a.out`
Test server: compile tests/hostsim.c with core.c and wire.c, run it, then `node host/relay.js --test`.

## 5. Run steps (Windows)
    cd /d %USERPROFILE%\qnx800
    qnxsdp-env.bat
    cd /d C:\sat-rescue
    build.bat
    deploy.bat VM_IP
    ssh -o MACs=hmac-sha2-256 root@VM_IP
    sh start.sh
Second window: `cd /d C:\sat-rescue` then `node host\relay.js VM_IP`, open http://localhost:8080.
Stop: Ctrl+C, `sh stop.sh` (needed before copying again).

## 6. Chunks, in order
**A. Build and run on QNX (MUST).** Fix compile/runtime errors. Pass: badge LIVE: QNX 8.0, level 1 dockable.
Watch for: start.sh line endings, `slay` options, posix_spawn of ./camera and ./hog, name_attach errors.

**B. Verify chaos on QNX (MUST).** K: camera offline then back, flight keeps working, downtime shown.
O in protected mode, then P and O in flat mode. Record real misses and max jitter. If flat shows no misses,
raise hog count in supervisor.c (check VM CPU count); report honestly whatever happens. Pass: screenshots of both.

**C. Docs of results (MUST).** docs/performance.md (method, VM config, measured numbers, limits),
docs/architecture.md, update README. Public GitHub repo with LICENSE. Push early.

**D. Menu and missions (SHOULD).** Video-game style start screen over live 3D, left-aligned buttons:
Play, Continue, Achievements, local best-times board. Targets use real orbit data with nicknames:
"Grandpa Scope" (low orbit ~500 km) and "Naija Eagle" (geostationary, 42.5 E). Set orbit rate per target,
state any speed-up. Levels 2-3 may have two satellites. Cute, distinct designs made in code.

**E. Visuals (SHOULD).** Sun with glow, moon, shooting stars, better Earth, holographic HUD, clean menus
(inspired by sci-fi games, nothing copied). Toggle: simple flight data / raw flight data. Must run on a modest PC.

**F. Video and submission (MUST, Tue morning).** Under 3 min: problem 20 s, docking 40 s, camera kill 30 s,
overload comparison 40 s, architecture and QNX APIs 30 s, impact 20 s. Write description; pick category.

**G. Debris Derby (ONLY if A-C done by Mon 6 PM).** You vs a rival robot (its own QNX process) bump tumbling junk
into the opponent's capture ring, 3 minutes, boost, refuel rings, no friction. Own art, name, rules.

**Later / after deadline:** online multiplayer (needs hosted server), hosted public demo for community vote,
rotation/attitude control, business outreach.

## 7. Background for story and pitch (re-check before quoting)
- Swift rescue craft failed on attitude control, 2026: https://www.satellitetoday.com/technology/2026/08/19/katalyst-link-mission-is-unable-to-rescue-nasa-swift-observatory/
- NASA asked industry about boosting/retiring Hubble; reentry est. 2033-34: https://www.natureworldnews.com/articles/73758/20261106/nasa-opens-door-private-missions-that-could-boost-upgrade-safely-retire-hubble-telescope.htm
- NigComSat-1R: launched Dec 2011, 15-year design life, +2 extension, replacements planned 2028-29; fuel status unknown,
  do not call it failing: https://www.thisdaylive.com/2026/04/16/why-nigeria-needs-another-satellite-in-orbit/
- Business idea (unvalidated): docking/fault rehearsal software for servicers, operators, universities.
  Contact NIGCOMSAT / national space agency after submission. No cost-saving claims without evidence.

## Update 14 Dec 03:30
Chunk D/E first pass done in web/ only: Sat Rescue menu, 3 targets, faces, sun, moon, shooting stars,
achievements, local best times, raw data view. Backend unchanged. Chunk A (run on QNX) is still first.
Pitch roadmap (not built): "Guardian" satellite health warnings and "Handshake" open manoeuvre-agreement
protocol between operators. Both unvalidated; existing services include SpaceX Stargaze, TraCSS, Kayhan.
Line: "Sat Rescue today rehearses a rescue; next, it helps satellites avoid needing one."

## Update 14 Dec 03:50
User rejected the boxed menu. Keep this style: Mass Effect inspired (own art), left-aligned text-only items,
orange highlight bar, thin HUD lines, logo top-left, robot as hero on the right. Items: Play, Continue,
Select Mission, Achievements (includes best times). Robot redesigned with head, arms, grippers, thrusters, wings, dish.

## Update Mon 14 Dec, about 11:15 (v6)
- Menu: mission wheel, then difficulty wheel (Cadet / Pilot / Emergency) with Assist ON/OFF. Keep this style.
- Mission picks the satellite shown (same physics for all). Difficulty picks the faults.
- Assist off = SR_CMD_NOASSIST (0x10): flight computer skips the collision guard. Unit test and browser check with the Linux test server pass. NOT built or run on QNX.
- Proposed, not yet approved: AUTOPILOT inside the QNX flight process (logic can start from the scripted pilot in tests/test_core.c), then a 4-view camera switcher. Do the first QNX build before either.
- Deferred to "what's next": webcam hand tracking, robot-arm repair, object selection panels.
