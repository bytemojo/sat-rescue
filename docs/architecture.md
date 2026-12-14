# Sat Rescue Architecture

Sat Rescue uses separate QNX processes connected by QNX message passing and a host relay.

```text
Browser
  |
  | WebSocket
  v
host/relay.js
  |
  | TCP port 9000
  v
bridge
  |
  | name_open / MsgSend
  v
flight -> world
```

## Processes

- `world` runs at 100 Hz and owns the portable mission simulation.
- `flight` runs at 50 Hz, filters sensed state, detects faults, checks the collision guard, and sends commands to `world`.
- `bridge` relays browser JSON-line commands over TCP and QNX MsgSend.
- `supervisor` launches and restarts `camera`, and creates CPU hog processes for the chaos lab.
- `camera` sends heartbeat pulses to `flight`.
- `hog` is a bounded CPU-load process used in the overload experiment.

## QNX APIs

The implementation uses `name_attach`, `name_open`, `ConnectAttach`, `MsgSend`, `MsgReceive`, `MsgReply`, periodic pulses, `MsgSendPulse`, disconnect pulses, `SCHED_FIFO`, `SCHED_RR`, `posix_spawn`, `waitpid`, and `kill`.

## Data path

The browser sends pilot commands and chaos commands through the WebSocket relay. The relay forwards them to `bridge` using the text protocol on TCP port 9000. `bridge` validates and sends them to `flight` and `supervisor`.

`flight` sends the pilot state to `world`, then returns one JSON line containing position, faults, health, timing, camera state, priority, and deadline information.
