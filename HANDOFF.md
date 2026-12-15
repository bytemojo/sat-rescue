# Sat Rescue: AI handoff (Tue 15 Dec 2026, about 01:00 Lagos)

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
