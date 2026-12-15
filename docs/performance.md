# QNX Performance Measurements

These are the results of a single run inside a virtual machine. They show the effect of priority; they are
not a hardware benchmark.

Test environment:

- QNX 8.0 VM in VMware
- VM address: `192.168.208.128`
- Flight process: 50 Hz, priority 40 in protected mode
- Hog process priority: 10
- Browser: `http://localhost:8080`

## Camera recovery

Pressing `K` removed the camera process. The displayed live state returned with:

- Camera OK: `1`
- Camera frames: `9587`
- Camera restart/down time: `1516 ms`

The browser returned to a live camera state after the supervisor restarted the process.

## 20-second overload comparison

The overload button starts CPU-bound hog processes for 20 seconds.

| Mode | Deadline misses | Maximum jitter |
|---|---:|---:|
| PROTECTED | 2 | 17923 µs |
| FLAT | 912 | 19997 µs |

The protected and flat values are the numbers displayed in the browser Chaos lab table.
