# QNX Robot Test Bench

Sat Rescue provides a browser interface and a QNX process backend for fault-injection experiments.
The browser sends JSON-line commands; QNX owns the pilot state, sensor filtering, repair state, job state,
priorities, process restarts, and reported telemetry.

## JSON protocol

- `P <seq> <up> <forward> <right> <flags> <level>` sends pilot or repair flags.
- `X <action>` sends a one-shot or held fault action.
- `CFG <key> <value>` sends a test parameter.
- A state JSON object is returned for every telemetry exchange.

## Safe parameters

| Key | Range | QNX effect |
|---|---:|---|
| `hog_count` | 1-32 | Number of CPU hog processes |
| `overload_seconds` | 1-300 | Hog lifetime |
| `comms_drop_seconds` | 0-120 | Timed comms-drop length |
| `comms_delay_ms` | 0-2000 | Bridge command delay |
| `comms_loss_pct` | 0-100 | Random command-loss percentage |
| `sensor_noise_pct` | 0-100 | Sensor noise scale |
| `camera_restart_ms` | 0-30000 | Camera restart delay |
| `flight_restart_ms` | 0-30000 | Flight-process restart delay |
| `deadline_budget_us` | 100-100000 | Reported deadline budget |

Unknown keys and malformed values are rejected. Valid values are clamped to the documented range and echoed
in the state line. Hostile and Standard presets are scenario choices, not evidence of a pass or failure.

## Downloads

Master Control can download the mission log, telemetry CSV, test report, and scenario JSON. A scenario JSON
can be loaded again in the browser. Reports state which measurements were produced and never invent missing
data.

This is a VMware/VM demonstration test bench, not certified robot or flight-test equipment.
