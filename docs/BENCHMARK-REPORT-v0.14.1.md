# N/RGB v0.14.1 CPU/RAM benchmark report

Owner: Musa01. Licence/copyright: Dawood Musa (GPL-3.0).
Environment: Linux build VM, Release build, core benchmark binary
(`cpp/tests/benchmark_core.cpp`). These are **not** Windows or
physical-hardware numbers; Windows startup/idle/Apply latency and
30-minute on-PC stability remain UNVERIFIED until a supervised PC
test. No PC test and no colour command were done for this build.
v0.14.1 changed only UI scaling/hit-testing and detection fallback;
no engine or effects code changed.

Measured (this run):
- Rainbow 360 LEDs: 0.0093 ms/frame; 120 LEDs: 0.0031 ms/frame.
- Meteor/Wave 360 LEDs: 0.0380 / 0.0350 ms/frame.
- Custom 360 LEDs: 0.0004 ms/frame.
- Database load (4 verified + 494 identification): 7.706 ms.
- Profile save 0.495 ms, load 0.100 ms (20 devices).
- Detection scan: 0.0224 ms; vendor match (300 names): 0.0553 ms.
- Identical static apply x100: 2 writes total (duplicate-write skip).
- Idle wait 500 ms: process CPU 0.08 ms (0.02% of one core).
- Prolonged session (20000 frames + 50000 log lines): RSS
  8308 -> 8328 kB (no leak growth beyond log ring).
- RSS: 3572 kB start, 8528 kB end of benchmark.
- Backend registry: 43 backends, authorize x20000 in 0.194 ms.

No performance regression versus v0.14.0 core figures (rainbow 360
LEDs was 0.0083 ms/frame; database load ~4.7 ms on a quieter run —
both are single-run VM numbers). Event-driven design kept: no
polling timer, no background service, duplicate writes skipped,
animation frames only while something animates.

Honesty: Currently works with ASUS motherboards only. Support for
other motherboards is coming soon. RAM: CORSAIR COMPATIBLE via iCUE,
most brands DETECTED ONLY, Crucial/KLEVV UNSUPPORTED, nothing
VERIFIED. No unsafe SMBus/I2C write exists.
