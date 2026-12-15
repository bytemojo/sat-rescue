# Devpost text (paste into the form)

**Category:** Robotics & Medical
**Codelab URL:** https://github.com/bytemojo/sat-rescue/blob/main/docs/codelab.md
**Tagline:** Rehearse a satellite rescue while the systems fail around you, with the flight computer running on QNX 8.0.

## Inspiration
A robot sent to service a satellite cannot be rescued itself. Its control software has to keep working when a
sensor lies, a thruster sticks or another program crashes. I wanted people to feel that, not just read it.

## What it does
You fly a servicing robot to dock with three satellites. Difficulty adds real faults to the simulation: noisy
sensors, radiation-corrupted readings and a stuck thruster. A chaos lab lets you kill the camera process or
overload the CPU while you fly.
Press T and the flight process on QNX docks by itself, using only its filtered sensor estimate.
Camera views switch with C, including an inspection view that goes dark while the camera process is down.

## How it uses QNX 8.0
- Separate processes for world, flight, bridge, supervisor and camera, talking by synchronous message passing.
- Timer pulses drive the control loops; the pulse carries the priority.
- Camera heartbeat by MsgSendPulse; the kernel's disconnect pulse reports its death; the supervisor restarts it.
- Fixed priorities protect flight. In one 20 s overload run in a VM: 2 missed deadlines protected, 912 flat.

Files and functions are listed in the README table.

## How AI was used
AI wrote most of the code and documents. I chose the idea and design, built and ran it on QNX, and collected the
measurements. Features were only claimed after they ran.

## Challenges
Connecting a Windows host to a QNX VM, keeping every number on screen honest, and learning that changing a
thread's priority is not enough when its pulses carry the old one.

## Who it is for
Students and teams learning fault-tolerant control, and a starting point for operator rehearsal tools. It is a
training simulator, not flight software: physics and faults are simplified and there is no rotation control.

## What's next
Rotation control, robot-arm module replacement, and other operator inputs such as a game controller or hand
tracking.

## Video outline
Keep the recording under 3 minutes:

1. 0:00-0:20 - Explain the problem: servicing a satellite safely while faults and failures occur.
2. 0:20-0:50 - Open the live browser, show the QNX live label, and explain the 3D mission.
3. 0:50-1:20 - Dock manually or press T to show the in-flight autopilot.
4. 1:20-1:45 - Press K, show the camera offline state, and show its recovery.
5. 1:45-2:25 - Press C through the camera views. Show inspection going dark if the camera is down.
6. 2:25-2:45 - Run P and O in PROTECTED and FLAT modes. State only the verified single-run counts: 2 misses protected
   and 912 misses flat.
7. 2:45-3:00 - Show `README.md`, `cat /dev/satrescue` if it is running, and the public GitHub repository. End with
   the reuse and operator-training limitation: this is a simulator, not flight software.
