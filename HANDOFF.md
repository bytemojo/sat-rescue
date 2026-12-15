# Sat Rescue: AI handoff (updated Tue 15 Dec 2026)

## START HERE
- **C5 (deorbit job) is WRITTEN and Linux-tested, never built on QNX** (`flight.c`, `status.c`, `protocol.h` changed: they must be compiled with qcc before anything is claimed).
- **C7 (four judge faults) is WRITTEN and Linux-tested, never run on QNX.** The supervisor now starts flight; `start.sh` changed.
- **The build list is `TODO.md`.** Work its chunks in order, one at a time. Chunks C1 (sound/SFX), C2 (Master
  Control + HUD restyle) and C3 (contracts, briefing, payout, complete screen) and C4 (mission log download) are DONE and browser-tested on the test server only. Not yet built or run on QNX (the
  backend was not changed in C1/C2, so the existing 7 programs are unchanged).
- Direction changed on 15 Dec: docking is now only the entry ticket. The game is the **service job after docking**
  (deorbit, repair, multi repair, timed, failure drill), paid in dollars. See `TODO.md`.
- These older notes below are **overridden**: "Not doing: robot-arm repair" (now planned, chunks C8-C10),
  and "UI (do not restyle)" (the HUD is restyled; the main menu is to be redesigned in C6: buttons left, orbital Earth right).
- Still true: control logic stays in QNX, never in browser JS; never claim anything works until it has run;
  no trademarks; commit after each chunk. Nothing from this session is committed yet (`git status` shows changes).
- Deadline: the older text below says 15 Dec 20:00 Lagos. Lenny said "about a day". Confirm on devpost before planning.
- **Priority rule (Lenny, 15 Dec): QNX integration and real-time behaviour first; UI, game feel and visuals last.** See "BUILD ORDER (revised)" at the top of `TODO.md`. It overrides chunk numbers.
- Master Control: key `M` toggles the judges' panel inside the game. Sound: `N` mutes.
- **New (15 Dec): chunk C7B, Master Control v2 / Test Bench**, added to `TODO.md` after C7: readable labels, on/off switches
  (autopilot, camera, comms, sensors), collapsible panels, screen modes (Full / Overlay / Clean, key `H`), test parameters and presets,
  exports (CSV, test report, scenario file). Four sub-chunks C7B-1 to C7B-4. **C7B-1 is DONE** (browser-tested on the test server only); C7B-2 to C7B-4 not started. Goal: the game is also a test bench for robot software on QNX.

---

## Earlier handoff (Tue 15 Dec 2026, about 01:00 Lagos)

## Deadline
Tue 15 Dec, 14:00 EST = **20:00 Lagos**. Submit by **15:00 Lagos**. https://qnx.devpost.com/
Solo entrant: Lenny. Category: Robotics & Medical.

## How to work with Lenny
Plain words, short replies, one copy-paste step at a time. Windows PC + QNX 8.0 VM in VMware.
Lenny builds through VS Code Copilot agent. Limited AI credit: finish and save one chunk at a time.
Never claim anything works until it has run. Never invent measurements. No third-party trademarks.

## State
- Source of truth: https://github.com/bytemojo/sat-rescue (commit 1090146). Folder on PC: C:\sat-rescue.
- VERIFIED LIVE ON QNX (reported by Lenny, Mon 18:07): protected 2 misses vs flat 912 in a 20 s
  overload; max jitter 17923 vs 19997 us; camera restart 1516 ms (includes a deliberate 1.5 s delay).
  One run, in a VM. Quote the miss counts, not the jitter.
- VM IP 192.168.208.128. Root login is the dev image default. ssh/scp need
  `-o MACs=hmac-sha2-256 -o PubkeyAuthentication=no`. QNX setup puts GNU tar first on PATH:
  use C:\Windows\System32\tar.exe. Copy to `root@IP:` (not `:/`).
- UI (do not restyle): orange selector, interlocking framed buttons, mission wheel, difficulty wheel
  with Assist ON/OFF. No headers or hint panels in menus.

## Chunks, in order
0. This handoff. DONE.
1. DONE: docs/codelab.md (Best Codelab prize; its URL goes in the submission form field).
2. WRITTEN, tested off QNX only: autopilot inside flight (flag 0x20, key T) + camera views (key C).
   Build on QNX by 10:00.
   If not working by 10:30, `git checkout .` and ship without it.
3. Devpost text is drafted in docs/devpost.md. Video under 3 min, public on YouTube, must show it running on QNX. By 12:00.
4. Devpost submission. By 15:00.
Not doing: robot-arm repair, anchoring legs, robot redesign, rotation control, webcam gestures,
modular hardware screens. Put them under "What's next".

## Fixed in chunk 1
- deploy.bat had become an empty file in the repo; restored. README stray "." removed. VM caveat added.

## Priority list (Lenny: work down it one at a time, do not discuss time)
1. Autopilot + cameras on QNX (written). 2. /dev/satrescue resource manager (written, never compiled by qcc).
3. Kill flight process: supervisor restarts it, robot holds. 4. Live deadline-miss graph. 5. Restyle in-game HUD.
6. Briefing + score card. 7. Robot polish. 8. Generated sound. 9. Power module repair task. 10. Online demo,
labelled browser-only. Skip webcam gestures and rotation. After each: build on QNX, commit, then the next.

Added after item 1: blue guide-path halo (key G), browser only, tested with the test server.

## Future todo (near the final step, visual polish)
- Make the satellites model-accurate: research public references for a space telescope (Grandpa Scope) and a
  geostationary comms satellite (Naija Eagle) and match their real proportions, panels, dishes and antennas.
  Keep the nicknames and cute eyes. No logos, trademark names or third-party 3D models.

## Submission needs
Public repo + open licence (done), build/run instructions with QNX 8.0, target (x86_64 VMware VM),
toolchain (qcc -Vgcc_ntox86_64), text description, video, category, list of QNX files/functions
used (README table), codelab URL.

## Criteria (equal weight)
Technological Implementation, Design, Potential Impact, Innovation & AI Creativity.
Say honestly how AI was used: AI wrote most of the code, Lenny directed, built, tested on QNX.
