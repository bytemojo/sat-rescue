# Sat Rescue: build plan (TODO)

Written Tue 15 Dec 2026. Read `HANDOFF.md` first for how to work with Lenny and for the QNX/VM facts.
This file is the **build list**. Work one chunk at a time, in order. After each chunk: test, update the
status table below, commit, then stop or continue.

> **Deadline check.** `HANDOFF.md` says Devpost closes 15 Dec 2026, 14:00 EST (20:00 Lagos), submit by 15:00 Lagos.
> Lenny said on 15 Dec that he has "about a day". Confirm the real deadline on https://qnx.devpost.com/ before
> starting. **Reserve the last chunk (video + Devpost) no matter what.** If time is short, use the
> "Ship line" below.

## BUILD ORDER (revised Tue 15 Dec, Lenny): QNX backbone first, looks last

Lenny's rule: **everything that proves real QNX integration and real-time behaviour comes first. UI, game feel and
visual quality come last**, because they matter least for the hackathon. This order **overrides the chunk numbers**
below (the numbers stay only as names). Where a chunk has both a QNX part and a visual part, do the QNX part now
with a plain, working UI, and leave the polish for the last block.

**Block A: QNX backbone (do now, in this order)**
1. **Gate (Lenny, on the VM):** `build.bat`, copy, `sh stop.sh`, `sh start.sh`; check C5 (deorbit job line in `cat /dev/satrescue`)
   and C7 (the four judge faults). Nothing below is claimed until this has run. Fix whatever qcc rejects first.
2. **C7B-2** held switches on QNX (camera, comms, autopilot, sensor, overload) with QNX-confirmed state in the state line.
3. **C7B-3** test parameters through one strict, clamped `CFG` message (tier 1 first: overload, comms delay/loss, sensor noise,
   camera and flight restart delay, deadline budget).
4. **C10** autonomy through comms loss: a running job keeps going inside flight while the link is down. The key QNX demonstration.
5. **C8 (QNX part)** repair state machine in `flight` (diagnose, select, unlatch, extract, insert, lock, verify), driven by simple
   buttons; no fancy visuals. Reported in `/dev/satrescue`.
6. **C7B-4** exports and the **Readiness run** (telemetry CSV, test report with pass/fail, scenario file, `docs/test-bench.md`).
7. **C9** contracts 3 and 4 (several parts, spares, ground-contact clock), data table plus the same state machine.

**Block B: prove and submit (do not skip; do it before any visual work)**
8. **C12** full QNX verification run with real numbers, README/STATUS/HANDOFF/`docs/devpost.md`, video under 3 min, Devpost submission.
   Submit a complete entry here. Devpost can be edited until the deadline, so visuals added later can still go in.

**Block C: looks and feel (only after Block B, as time allows)**
9. **C6** main menu redesign. 10. **C11** polish: music, robot and satellite models, repair highlighting, mission-complete flourish.
11. Extra layout polish for Master Control (key-hint overlap, camera line folding).

C7B-1 (layout, switches, folding, screen modes) is already done and counts as the "plain working UI" for Block A.

## The idea in one paragraph

Docking is only the entry ticket. The game is the **service job you do after docking**: push a dead satellite out
of orbit, swap a failed module, repair several parts, work against a ground-contact clock, and finish the job
even when the autopilot or the comms link fails. You get paid per contract. The point of the whole thing is to
show **QNX handling real-time control and failures**: the browser draws and takes input, QNX decides and
recovers. A "Master Control" panel inside the game lets judges inject faults and watch QNX react.

## Rules (do not break these)

1. Never break the working QNX demo. After every chunk: `build.bat`, copy to QNX, `cat /dev/satrescue` still works.
2. Control logic (autopilot, job/repair sequence, fault recovery) lives in the QNX processes, **not** in browser JS.
   The browser selects a contract, sends clicks/keys, and displays what QNX reports.
3. Never claim a feature works until it has run. Label host-simulator results "test server, not QNX".
   Never invent measurements. Quoted QNX result so far: protected 2 misses vs flat 912 in a 20 s overload (one run, VM).
4. No third-party trademarks, logos or ripped models inside the game or the Devpost text.
5. Browser sound is generated in code (Web Audio). No audio files, no licences.
6. Build in small chunks; one chunk per AI session if credit is low.

## Design decisions already made (from the chat with Lenny)

- **Master Control** is a toggle **inside the game** (key `M` or the top-left button). No separate page.
  It holds everything judges need: live QNX numbers, fault injection, raw data, sound. It sits outside the
  normal game loop: the game never depends on it. Remembered between sessions.
- **Contracts replace the old mission wheel.** Five contracts (below). Each one sets the satellite, the faults
  and the payout from a data table (`web/missions.js`), so adding one means adding a row, not code.
- **Payout is in dollars, scaled for a game** (real servicing contracts are far larger; say so in the log and docs).
- **Mission complete screen**: time, payout breakdown, QNX stats, **Download mission log** button.
- **Repair = "USB for space" modules.** Keyed shapes with a colour outline per subsystem, a quarter-turn locking
  collar (the "screw"), and a power/data connector that shows green only when seated and locked.
  Unlatch, do not drill: drilling makes debris.
- **Three ways to repair**: Autonomous (QNX does it), Assisted (click part, click spare, click socket; arms do it),
  Manual (keyboard arms; **stretch, cut first**).
- **Camera rule:** only the robot's onboard feed drops when comms fail. Orbital and the third-person
  "other satellite" view stay live. The robot must finish the job on its own.
- **Main menu (overrides the old "do not restyle" rule):** buttons stacked on the **left, left-aligned**,
  a slowly rotating orbital view of Earth on the **right**. Clean, cinematic, Mass Effect style: angular
  frames, orange highlight, cyan data, thin lines, lots of dark space. Keep Saira font.

## Contracts (data, not code)

| # | Contract | What you do | Payout | New challenge | QNX behaviour shown |
|---|---|---|---|---|---|
| 1 | Deorbit | Dock, then push the dead satellite off orbit until it decays | $150,000 | first job after docking | job state machine in flight |
| 2 | Single repair | Dock, swap one failed module (antenna) | $200,000 | shape/colour matching, lock | keyed connect + verify |
| 3 | Multi repair | Dock, swap several parts from a limited spares tray | $250,000 | wrong part costs money | inventory and diagnosis |
| 4 | Timed repair | Same as 3 under a ground-contact window | $275,000 | countdown, time penalty | deadline handling |
| 5 | Failure drill | Autopilot drops out mid-job; then comms drop and the robot finishes alone | $300,000 | assisted/manual takeover, autonomy | link loss, recovery, autonomy |

Payout = contract value - fuel used - damage - wrong parts - late time. Never below $0.

## Status

| Chunk | What | Status |
|---|---|---|
| C1 | Sound engine and button SFX | DONE (browser-tested on the test server) |
| C2 | Master Control toggle and restyled HUD panels | DONE (browser-tested on the test server; not yet on QNX) |
| C3 | Contract table, mission flow, payout, complete screen | DONE (browser-tested on the test server; not on QNX) |
| C4 | Mission log download | DONE (browser-tested on the test server; not on QNX) |
| C5 | Contract 1: deorbit job in QNX | DONE on Linux (core tests + test server + headless browser). **Not built or run on QNX yet.** |
| C6 | Main menu redesign | TODO |
| C7 | Judge fault injection on QNX (comms drop, sensor corruption, autopilot off, kill flight) | WRITTEN. Linux only: core test, test server + headless browser. **Not built or run on QNX.** |
| C7B | **Master Control v2 (Test Bench)** | C7B-1 DONE (browser-tested on the test server, not on QNX). C7B-2, C7B-3, C7B-4 TODO. |
| C8 | Repair mechanic v1 (contract 2) | TODO |
| C9 | Contracts 3 and 4 | TODO |
| C10 | Contract 5: autonomy through comms loss | TODO |
| C11 | Visual and audio polish (robot, satellites, music) | TODO |
| C12 | QNX verification run, README/docs, video, Devpost | TODO (must not be skipped) |

**Ship line (revised):** a good submission is Block A steps 1 to 4 plus Block B. Steps 5 to 7 are bonus; move whatever is unfinished to "What's next" in `docs/devpost.md`. Block C is last and optional.
(Old ship line, superseded: C1 to C7, C7B-1 and C7B-2, C12.)
faults on QNX). Everything after C7 is bonus. Move unfinished items to "What's next" in `docs/devpost.md`.

---

## Chunks in detail

Each chunk lists the files to touch and an acceptance test. "Linux test" means the host test server
(`tests/hostsim.c` + `node host/relay.js --test`). "QNX test" means build, copy, run on the VM.

### C1. Sound engine and button SFX: DONE
- `web/audio.js`: synthesised effects (hover, click, back, on, off, warn, fault, lock, success, failure, cash).
  Every `<button>` clicks automatically; menu buttons tick on focus. `data-sfx="name"` picks another sound,
  `data-silent` opts out. Mute with `N` or the Master Control button, saved between sessions.
- Wired in `game.js`: dock success (+cash), crash/lost, thruster alarm, radiation, chaos buttons, T/C/G keys.
- Open: no music yet (C11). Sound is untested by ear; only that it loads and the mute works.

### C2. Master Control toggle and HUD restyle: DONE
- `index.html`: one `#master` panel (flight computer numbers, fault injection, tools) replaces the old `#qnx`,
  `#chaos`, `#raw` boxes. New angular sci-fi styling on all HUD boxes (CSS variables at the end of the style block).
- `game.js`: `setMaster`, `toggleRaw`, `setMuted`; keys `M`, `V`, `N`. Misses turn red when above zero.
- Known gaps: the bottom key hint line can overlap the docking box on narrow windows. Panels still use the
  old per-id wiring, so keep the element ids (`priority`, `misses`, `kill`, `stress`, `flat`, `m0`...).
- Linux test passed (headless browser, no console errors). **QNX test still to do.**

### C3. Contract table, flow, payout, complete screen: DONE
- Built: `web/missions.js` (5 contracts, `settle()` payout maths, `JOBS_READY` flag), briefing screen, complete overlay,
  total earned saved in `localStorage` (`save.cash`, `save.pay`). Fault-level buttons moved into Master Control
  ("Scenario faults", a judge override). Tests: `node tests/test_contracts.mjs`; full contract flown on the test server by headless browser.
- **Placeholder:** until C5/C8-C10 exist, every contract completes on docking. Set `JOBS_READY = true` in
  `missions.js` once the service jobs run, which also removes the "still being built" line in the briefing.
- Bug fixed on the way: after Next/Retry/R the old docked state paid the next contract at once. Guard: `stale` flag in `game.js`.
- Bug fixed: HUD boxes showed through the menu (CSS specificity). `body.menu .box { display:none !important }`.
- Original plan text kept below for reference.
- New `web/missions.js`: array of contracts `{id, name, client, satellite, level(faults), payout, jobs[], timeLimit}`.
- `game.js`: replace the mission/difficulty wheel use with contracts; keep `start(...)` plumbing. Keep assist toggle.
- Mission states: BRIEFING -> APPROACH -> DOCKED -> JOB -> COMPLETE/FAILED.
- Complete screen (HTML overlay): time, payout lines (contract, fuel, damage, wrong parts, late), total, QNX stats
  (deadline misses, max jitter, rejected readings, camera crashes), buttons: Next contract, Retry, Download log.
- Persist best payout and time in `localStorage` (existing `save`).
- Acceptance (Linux): contract 1 can be started, docked and ends on the complete screen with a dollar total.

### C4. Mission log download: DONE
- Built: `web/log.js` (pure recorder; `node tests/test_log.mjs`), wired in `game.js`. Key **L**, Master Control button and
  the "Download log" button on the complete screen all save `satrescue-<id>-<name>-<time>.json`.
- Format `satrescue-log-1`: `contract`, `events[]` (origin `operator` or `telemetry`), `samples[]` every 500 ms
  (each with `source` = `qnx` or `mock`), `summary` with the payout lines. A `note` field states what is QNX and what is browser-computed.
- A new log starts on every Accept, Retry and R. Crash/lost also finish the log (payout 0).
- Not done (optional): CSV export; a QNX-side log file written by `status.c`.
- Original plan text kept below for reference.
- Browser records a row about twice a second from the QNX telemetry stream plus events (fault injected, alarm,
  recovery, phase change). Each row carries `source` ("qnx" or "mock"). Header says which numbers come from QNX
  and which from the browser simulation, and that payouts are game values.
- "Download mission log" saves JSON (and CSV if cheap). Filename `satrescue-<contract>-<time>.json`.
- Optional later: a QNX-side log through the `status` resource manager. Not needed now.
- Acceptance: file downloads after a mission, opens, and labels mock vs qnx correctly.

### C5. Contract 1: deorbit job inside QNX: WRITTEN, Linux-tested only
- Built: `sr_job_t` + `sr_job_step` + `sr_job_progress` in `core.c/.h` (phases NONE, READY, BURN, DONE, FAILED). Pilot flag `SR_CMD_JOB` (64) runs the
  burn, clearing it pauses. Constants: 3.0 m/s delta-v at 0.075 m/s^2 = 40 s, about 24 % fuel. The world is frozen once docked, so the job keeps its own
  delta-v and fuel; `flight.c` reports `fuel = world fuel - job fuel`. New state fields `job_phase`, `job_progress` (JSON `job`, `job_progress`).
  `status.c` prints a "service job" line in `/dev/satrescue`. `hostsim.c` mirrors it. Link loss (no pilot messages) drops the flag, so the burn pauses (C10 changes that).
- Browser: key **B** or the Service job box starts/pauses the burn; the pair sinks toward Earth with a reentry glow; the complete screen appears 2.5 s after DONE.
  `hasJob(c)` in `missions.js` marks contracts with a real job (only contract 1); the others still complete on docking.
- Tests: `tests/test_core.c` (job cases), full run on test server by headless browser: docked at 139 s, burn 40 s, fuel 76 to 52, payout shown.
- **QNX to do:** `build.bat` (flight.c and status.c were edited but never compiled by qcc), copy, `sh start.sh`, `cat /dev/satrescue` should show the service job line, fly contract 1.
- Original plan text kept below for reference.
- `backend/common/core.h/.c` (portable, testable): add job phase to the world/flight state: after DOCKED,
  `JOB_BURN` accumulates delta-v from a retrograde push until the orbit decays past a threshold, then `JOB_DONE`.
  Docked pair keeps moving together. Fuel is spent. Add unit tests in `tests/test_core.c`.
- `protocol.h` / `wire.c`: add `job`, `job_phase`, `job_progress` to the state line and a job command to the pilot line.
  Keep the parser strict (`sr_parse_pilot` rejects junk).
- `flight.c`: run the job step at 50 Hz in the same loop. `hostsim.c`: mirror it so the Linux test works.
- `game.js`: show job progress; satellite visibly trails off and falls.
- Acceptance: Linux test passes; `build.bat` builds 7 programs; QNX run shows the job finishing; `cat /dev/satrescue`
  prints the job phase (add a line to `status.c`).

### C6. Main menu redesign (LAST: Block C)
- `index.html` + `game.js` menu code: left column of buttons (Play / Continue / Contracts / Achievements /
  Master Control / Sound), left-aligned. Right two thirds: a clean orbital view of Earth with the robot and a
  target in orbit, slow camera drift. Remove the centre wheel. Keep keyboard navigation and the sounds from C1.
- Style: Mass Effect feel. Angular chamfered frames, single orange accent for focus, thin cyan lines,
  small-caps labels, subtle scan line or grid, no clutter. Contracts screen as a board of cards (name, payout, tag).
- Acceptance: menu usable by mouse and arrow keys; fits 1280x720 and 1920x1080; no console errors.

### C7. Judge fault injection on QNX: WRITTEN, Linux-tested only
- Four buttons in Master Control (Fault injection), chaos actions 4 to 7 in `protocol.h`:
  4 **Drop comms** (bridge keeps answering with read-only queries but stops forwarding pilot commands for 8 s; flight sees silence, holds position, raises `SR_ALARM_LINK` 0x10).
  5 **Corrupt sensor** (bridge -> flight -> world `upset` flag; world corrupts 75 readings at any level; flight rejects them, the counter shows how many).
  6 **Autopilot off** (flight strips the AUTO flag until the pilot sends a message without it; the browser hands over and says so; refused if the autopilot was not on).
  7 **Kill flight** (supervisor SIGKILLs flight and restarts it after a deliberate 1 s; supervisor now launches flight, so `start.sh` no longer does).
- Browser shows what QNX reported and the recovery time in the Master Control log line. The robot's own camera view goes to NO SIGNAL while the link is down.
- Known limits: killing flight mid-burn restarts the burn from 0 (the job state lives in flight). A comms drop pauses the burn (C10 changes link loss so a running job continues).
- Tests: `tests/test_core.c` (chaos parsing, injected corruption still docks), headless-browser run of all four buttons on the test server (`hostsim.c` mirrors them, labelled NOT QNX).
- **QNX to do:** `build.bat` (all of bridge, flight, world, supervisor, status changed; they compile cleanly against stub headers only), copy, `sh stop.sh`, `sh start.sh`, press each button.
  Unverified on QNX: that a killed flight's `name_attach` name disappears so the restarted one can register again.
- Original plan text kept below for reference.
- New chaos actions in `protocol.h` and `supervisor.c` or `bridge.c`:
  1. **Drop comms** (bridge stops forwarding for N seconds; flight already holds position when pilot messages stop).
  2. **Corrupt sensor** (world raises `SR_FAULT_UPSET` on demand; flight rejects readings).
  3. **Autopilot off** (clear the AUTO flag in flight).
  4. **Kill flight** (supervisor restarts it; robot holds). Move flight launch from `start.sh` into the supervisor.
- Master Control: add one button per action, a live "what QNX did" log line, and a recovery timer.
- Update `stop.sh` (supervisor now owns flight) and `start.sh`.
- Acceptance: each button, pressed on QNX, produces a visible reaction and a recovery in telemetry.

### C7B. Master Control v2: the Test Bench (C7B-1 done, rest TODO)

Why: Sat Rescue should be more than a game. Judges, and any team testing robot software on QNX, should be able to
open Master Control and run real tests: switch things on and off, change conditions, watch what QNX does, and take
the data away. Treat it like a real test application, not a debug panel. Name in the UI stays "Master Control";
subtitle "Test Bench". The browser still only sends settings and draws; every effect that matters happens in QNX
(Rule 2). Anything that is browser-only is labelled "browser only".

Split into four sub-chunks so each one can be finished and saved alone. Do them in order.

**C7B-1. Look, labels, switches, panels (browser only, no backend change): DONE**
- Built: new `web/bench.js` (screen modes, folding, stats strip), `web/index.html` (new Master Control layout and CSS), `web/game.js` (wiring).
  Key `H` and the "Screen" button cycle Full / Overlay / Game only; Master Control also has a 3-button control for it. Mode is remembered.
  Every panel (Docking, Service job, and each Master Control section) folds by clicking its title; Collapse all / Expand all
  (Collapse all keeps the "Screen view" section open so Expand all stays reachable). Fold state is remembered.
  Real switches (`role="switch"`, ON/OFF pill, QNX or Browser tag): Autopilot, Protect flight priority, Guide path, Sound, Raw flight data.
  Fault buttons stay one-shot actions with plain labels and a "Last QNX reaction" line; they become switches in C7B-2.
- Honest gaps: the camera status line (`#cam`) is one line and does not fold (it hides in Overlay and Game only). In Overlay the
  Service job box stays visible so the burn button is reachable (key `B` works in every mode). The bottom key-hint line can still overlap
  the Docking box on small windows (old known gap).
- Tests (Linux, test server, headless Chromium, 1280x720 and 1920x1080): 56 checks pass, no console errors: switches flip and mirror the
  top buttons and keys, folding and persistence, all three modes, M and H keys, restore button. **Not run on QNX** (no backend change).
- Original plan text kept below for reference.
- Human-readable labels everywhere. No raw ids or jargon without a plain explanation. Each number has a name, a
  unit, and a one-line tooltip (for example "Release jitter: how late the control loop started, in microseconds").
  Tabular numerals, aligned columns, good/warn/bad colours (green/amber/red), consistent spacing. Premium feel:
  same Saira font, chamfered frames, orange accent only for focus and active state.
- Two kinds of control, drawn differently:
  - **Switch** (stays on or off, shows ON/OFF state, `role="switch"`, `aria-checked`): Autopilot, Robot camera feed,
    Comms link, Sensor interference, CPU overload, Flight priority (Protected/Flat), Sound, Guide path, Raw data.
  - **Action button** (does it once, shows what happened): Restart flight computer, Download log, Reset to defaults.
  Each row: label, one-line description, state pill, and a tag showing where it runs (**QNX** or **browser only**).
- **Every panel collapses and expands**: Master Control sections, Docking, Flight computer, Service job, Camera.
  Chevron on each header; "Collapse all" / "Expand all"; remembered between sessions (`localStorage`, in try/catch).
- **Three screen modes**, cycled by key `H` and a 3-segment control at the top of Master Control:
  1. **Full**: everything visible.
  2. **Overlay**: game view with one slim translucent strip of key stats (link, autopilot, camera, deadline
     misses, max jitter, fuel, job progress) and the switches. All other panels hidden.
  3. **Clean**: game view only, no panels. A tiny always-visible corner button (or `H`) brings the rest back.
- Keep keys `M V N T C G L K O P B`; add `H` (screen mode). Update the key hint line.
- Acceptance (Linux): every switch shows the right state, every panel collapses, all three screen modes work at
  1280x720 and 1920x1080, no console errors, keyboard-only use works.

**C7B-2. Held switches on QNX (backend)**
- Today the judge faults are one-shot (comms drop 8 s, autopilot off until the pilot re-asks, camera kill restarts by
  itself). Make them real **on/off states** held by QNX until switched back:
  - **Robot camera feed**: new chaos actions to stop and start the camera process (supervisor). OFF = no heartbeats,
    flight raises the camera alarm, the robot view shows NO SIGNAL. ON = restarts and reports recovery time.
  - **Comms link**: bridge holds "link down" until switched back (keep an optional timer: 8 s / 30 s / until I switch it on).
  - **Autopilot**: switch on/off directly (same as `T`), and a "forced off" state flight holds against the pilot.
  - **Sensor interference**: world corrupts readings continuously while ON (flight keeps rejecting them, counter shows how many).
  - **CPU overload**: ON/OFF instead of a fixed 20 s (keep the 20 s run as the Overload experiment).
- New fields in the state line so the UI shows what QNX reports, not what the browser asked for: `link_up`,
  `autopilot_on`, `camera_on`, `sensor_fault_on`, `overload_on`. A switch turns green only after QNX confirms it.
- `protocol.h`: new chaos action numbers (keep the parser strict). `hostsim.c` mirrors them (badge: TEST SERVER).
- Acceptance: unit tests for parsing and state; Linux headless run flips every switch on and off; **QNX run:** each
  switch changes `/dev/satrescue` output and the browser. Unverified until run on QNX, and it must say so.

**C7B-3. Test parameters and presets (backend + browser)**
- A "Test conditions" section with sliders/steppers, each showing label, unit, default, valid range, and "applied by QNX".
  Candidates (pick what is cheap and real; drop the rest, do not fake any):
  sensor noise level, radiation upset rate, thruster stuck fault on/off and when it starts, comms drop length,
  comms delay (ms) and message loss (%) in the bridge, number of CPU hogs and overload length, starting fuel,
  starting distance and offset to the target, camera restart delay, deadline budget for the control loop.
- Presets: **Easy** (no faults), **Standard**, **Hostile** (all faults), **Hackathon demo**, **Custom**. "Reset to defaults".
- Plumbing: one strict config message (`CFG <key> <value>`) browser -> bridge -> flight/world, values clamped in
  `core.c` (`sr_cfg_t`, unit-tested, out-of-range rejected and counted). QNX echoes the active values in the state
  line; the UI shows the echoed value and flags any that differ from what was asked.
- Changing a parameter during a run is allowed only where it is safe; otherwise it applies on next Restart and says so.
- Acceptance: unit tests (clamping, rejection); Linux run on each preset; QNX run on at least Standard and Hostile.

**C7B-4. Export and reuse (browser, plus docs)**
- **Downloads** from Master Control, one "Export" section: mission log (JSON, done in C4), **telemetry CSV**
  (the 500 ms samples, with `source` column), **test report** (one readable file: scenario and parameters used,
  faults injected with times, what QNX did, recovery times, misses, jitter, pass/fail per check, payout), and
  **scenario file** (parameters + preset as JSON) with **Load scenario** so a team can re-run the same test.
- Pass/fail checks use fixed, written-down thresholds (for example "recovered within N ms", "zero deadline
  misses while protected"). The thresholds are shown in the UI and in the report. Never invent a measurement; a
  value the run did not produce is written as "not measured".
- `docs/test-bench.md` (new, short): how a team runs their own robot software through it: the JSON-line protocol,
  what each switch does in QNX, how to add a switch or a parameter (one row in the table plus one handler), and
  an honest note that this runs on a VM and is a demo test bench, not certified test equipment.
- Mention it in `README.md` and `docs/devpost.md` (Potential Impact: "a low-cost test bench for robot software on QNX").
- Acceptance: files download and open; a saved scenario loads and reproduces the same settings; report labels
  QNX vs test-server numbers correctly.

**Decisions (Lenny, 15 Dec)**
- "Downloadable interface" means downloadable **data** (log, CSV, test report, scenario file). No standalone download of the app.
- Choose parameters by what matters for **QNX testing and robot-readiness testing**, not for game effect.
  Priority order for C7B-3 (build tier 1 first; tier 2 and 3 only if cheap and real):
  - **Tier 1, real-time and fault tolerance (the QNX story):** CPU overload (number of hogs, length) and flight priority
    Protected/Flat; comms drop (length, or held) plus comms delay (ms) and message loss (%); sensor noise and corruption rate;
    camera off and camera restart delay; flight computer kill and restart delay; autopilot dropout.
  - **Tier 2:** control-loop deadline budget and loop rate (a core QNX idea: "does the loop meet its deadline under load");
    radiation upset rate; thruster stuck fault (on/off and start time).
  - **Tier 3:** starting fuel, starting distance and offset, orbit rate.
- Overlay stats strip: fixed top strip, not draggable.
- **Stretch, C7B-4: "Readiness run".** One button runs a fixed, written-down sequence (for example: overload, then comms
  drop, then sensor corruption, then camera off, then kill flight), with a pause between each. For each step it records
  what QNX reported and the recovery time, checks it against the stated threshold, and ends with a readiness report
  (pass/fail per step, nothing invented). Same sequence every time, so two teams can compare results. Only after C7B-1 to C7B-3 work on QNX.

### C8. Repair mechanic v1 (contract 2) (QNX state machine now, visual polish in Block C)
- Module standard in game terms: **keyed shape** (square, hex, triangle, round) + **colour** per subsystem
  (antenna cyan, solar amber, battery green, computer magenta), **quarter-turn locking collar**, **connector LED**.
- Satellite: highlighted removable parts with outlines; spares tray (inventory) on screen.
- Click flow: click highlighted part -> UNLATCH; click spare -> select; click matching socket -> INSTALL.
  Wrong shape will not seat: shake, red flash, fault sound, penalty.
- QNX side: the repair sequence is a state machine in flight (diagnose, select, unlatch, extract, insert, lock,
  verify), driven by the clicks. `Autonomous` runs the whole sequence from one button.
- Visible result: satellite status changes (antenna online, lamp turns green, face smiles).
- Acceptance: Linux test completes a repair; QNX run completes it with state reported by `/dev/satrescue`.

### C9. Contracts 3 and 4
- Several damaged parts, limited spares (one wrong or decoy), diagnosis decides which fits.
- Contract 4 adds a ground-contact countdown; late time reduces payout. Timer runs from QNX time (`t`).

### C10. Contract 5: autonomy through comms loss
- Part 1: autopilot cuts out mid-job; the player finishes in assisted/manual.
- Part 2: comms drop. Robot feed goes to NO SIGNAL; other cameras stay. In `flight.c`, the link-loss branch
  today forces HOLD; change it so a running autonomous job **continues** and finishes on its own, then
  reports when the link returns. This is the key QNX demonstration.
- Acceptance: with comms dropped, the job still completes and the log shows it.

### C11. Visual and audio polish (LAST: Block C)
- Music: generated ambient sci-fi loop (Web Audio), volume and mute in Master Control.
- Robot and satellites: nicer models (see HANDOFF "Future todo"); no real logos or ripped models.
- Orbital HUD, objectives panel, mission-complete flourish, repair highlighting.

### C12. Verify, document, submit (never skip)
- Run everything on the VM; record real numbers only. Update `README.md` (keys, contracts, Master Control),
  `STATUS.md`, `HANDOFF.md`, `docs/devpost.md` (move unbuilt items to "What's next", keep AI-use statement honest).
- Video under 3 minutes, public on YouTube, shows it running on QNX with Master Control faults.
- Submit on Devpost. Codelab URL goes in its form field (see `docs/devpost.md`).

---

## Test matrix

| Where | How | Proves |
|---|---|---|
| Unit | `cc -Ibackend/common tests/test_core.c backend/common/core.c -lm` | portable logic |
| Linux sim | `cc -Ibackend/common tests/hostsim.c backend/common/core.c backend/common/wire.c -lm -o hostsim`, run it, then `node host/relay.js --test`, open http://localhost:8080 | browser and protocol; **not QNX** (badge says TEST SERVER) |
| Syntax | `node --input-type=module --check < web/game.js` | no JS syntax errors |
| QNX | `build.bat`, `scp` the 7 programs + `start.sh stop.sh` (stop first: running files are locked), `sh start.sh`, `ssh ... "cat /dev/satrescue"` | the real thing |

Windows copy command (use `-o PubkeyAuthentication=no -o MACs=hmac-sha2-256`, password `root`, destination `root@192.168.208.128:`).
If `scp` says `dest open ... Failure`, the programs are still running: run `sh stop.sh` on QNX first.

## Honesty list for the submission

- AI wrote most of the code; Lenny directed, built and ran it on QNX.
- Only features that ran are claimed. Browser-only features are labelled browser-only.
- Payouts are game values. Physics is simplified (Clohessy-Wiltshire, orbital rate x5, no rotation control).
- Real-time numbers come from one VM run, not from hardware.
