# N/RGB v0.14.0 CPU/RAM benchmark report

Owner: Musa01. Licence/copyright: Dawood Musa (GPL-3.0).
Environment: Linux build VM, Release build, core benchmark binary
(`cpp/tests/benchmark_core.cpp`). These are **not** Windows or
physical-hardware numbers; Windows startup/idle/Apply latency and
30-minute on-PC stability remain UNVERIFIED until a supervised PC test.
No PC test and no colour command were done for this build.

Measured (this run):
- Rainbow 360 LEDs: 0.0083 ms/frame; 120 LEDs: 0.0030 ms/frame.
- Meteor/Wave 360 LEDs: 0.0356 / 0.0346 ms/frame.
- Custom 360 LEDs: 0.0004 ms/frame.
- Database load (4 verified + 494 identification): 4.717 ms.
- Profile save 0.174 ms, load 0.067 ms (20 devices).
- Detection scan: 0.0198 ms; vendor match (300 names): 0.0445 ms.
- Identical static apply x100: 2 writes total (duplicate-write skip).
- Idle wait 500 ms: process CPU 0.04 ms (0.01% of one core).
- Prolonged session (20000 frames + 50000 log lines): RSS
  8304 -> 8364 kB (no leak growth beyond log ring).
- RSS: 3536 kB start, 8496 kB end of benchmark.
- Backend registry: 43 backends, authorize x20000 in 0.204 ms.

No regression versus v0.13.0 core figures (rainbow 360 LEDs was
0.0080-0.0083 ms/frame; database load ~4.8 ms). The ecosystem sync
planner is allocation-light and event-driven: no polling timer, no
background service, duplicate writes skipped by the existing path.

Honesty: Currently works with ASUS motherboards only. Support for
other motherboards is coming soon. RAM: CORSAIR COMPATIBLE via iCUE,
most brands DETECTED ONLY, Crucial/KLEVV UNSUPPORTED, nothing
VERIFIED. No unsafe SMBus/I2C write exists.
