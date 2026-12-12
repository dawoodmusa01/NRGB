# N/RGB — Phase 2 benchmark report (low-resource optimization)

Measured 2026-12-12 on the Linux build VM (shared vCPU, load average
about 1.4–2.2 during the runs, so small numbers carry noise;
medians of 3 runs are reported). Release core (`-O2`), fake HID
transport and simulation only. **No PC test and no colour command
were done. Every Windows and real-hardware number is UNVERIFIED**
until measured on the owner's PC with the owner present; the
hardware acceptance checklist stays the gate for that.

Method: the same extended `cpp/tests/benchmark_core.cpp` was built
against the pre-Phase-2 core (from the Phase 1 backup) and against
the optimized core, then run 3 times each. Raw logs:
`optimization/benchmark-before.log`,
`optimization/benchmark-after.log` in the project tree.

## Before / after (medians of 3, Linux VM simulation)

| Measurement | Before | After | Change |
| --- | ---: | ---: | ---: |
| Rainbow frame, 120 LEDs | 0.0170 ms | 0.0030 ms | about 5.7x faster |
| Rainbow frame, 360 LEDs | 0.0513 ms | 0.0083 ms | about 6.2x faster |
| Meteor frame, 360 LEDs | 0.0369 ms | 0.0374 ms | unchanged (noise) |
| Wave frame, 360 LEDs | 0.0349 ms | 0.0348 ms | unchanged |
| Database load (4 verified + 494 identification) | 4.991 ms | 4.817 ms | about 3% faster |
| Detection scan, 32 HID interfaces, full database | 0.0437 ms | 0.0183 ms | about 2.4x faster |
| Vendor-process match, 300 process names | 1.1289 ms | 0.0423 ms | about 27x faster |
| No-device scan (no transport) | 0.0011 ms | 0.0012 ms | unchanged |
| Identical static apply x100 (writes / enumerations / opens) | 200 / 100 / 100 | 2 / 1 / 1 | duplicate packets and re-enumeration gone |
| Alternating colour apply x100 (writes / enumerations / opens) | 200 / 100 / 100 | 200 / 0 / 100 | every real change still sends; enumeration cached |
| Identical direct apply x20, 3x60 LEDs (writes / enumerations / opens) | 200 / 20 / 20 | 10 / 0 / 1 | one frame, then suppressed |
| Logger, 20,000 info lines, caller time | 9.706 ms | 11.537 ms | see note below |
| Idle wait 500 ms, process CPU | about 0.01% of one core | about 0.01% of one core | unchanged, event-driven idle |
| RSS after database load | 8216 kB | 7948 kB | about 268 kB less |
| RSS at benchmark end | 8352 kB | 8324 kB | about the same |
| Prolonged session (20,000 frames + 50,000 log lines) RSS growth | 0 kB | 0–60 kB across runs | bounded; log files capped by rotation |
| Profile save / load (20 devices, atomic + fsync) | 0.182 / 0.073 ms | 0.177 / 0.065 ms | about the same |
| Standalone NRGB.exe (MinGW Release, static) | 3,750,495 B | see release sizes below | gc-sections + strip |
| NRGB-core.exe (MinGW Release, static) | 3,185,101 B | see release sizes below | gc-sections + strip |

Logger note, honestly: under an artificial 20,000-line flood the
async logger's caller time is slightly worse than the old
synchronous buffered writer on this 1.5-vCPU VM (worker-thread
contention), and if the flood outruns the bounded 1024-line queue,
info lines are dropped and counted (`droppedCount`), never hidden.
What the change buys in the real app is different: the UI thread
never opens or writes the log file (the old UI log opened
`nrgb.log` on every entry and grew without bound), the file is
rotation-capped, error lines are a sync barrier so evidence is on
disk before the caller proceeds, and at real log rates (a few lines
per user action) the queue never fills. Flood throughput is not
the app's workload; bounded, non-blocking logging is.

Startup proxy (simulation only): database load + detection scan +
vendor-process match went from about 6.16 ms to about 4.88 ms of
core work. Real Windows startup also includes HID enumeration of
the actual machine, which only the owner's PC can measure —
UNVERIFIED.

UI frame time on Windows is UNVERIFIED. What is in place and
unchanged or improved by construction: partial repaint clipped to
the update region, hover repaints only when the hovered element set
changes, animation timer stops when toggles arrive, and GDI
brush/pen objects no longer accumulate per colour for the life of
the process (stock DC brush/pen, bounded wide-pen cache).

## What changed, by area

- CPU / device management: one HID enumeration per check pass
  serves detection and the controller probe (was three); the
  probed device path is cached so apply does not re-enumerate;
  vendor-process matching uses a precomputed catalogue index and
  the app keeps only catalogue names from the system process scan;
  device-change bursts coalesce adaptively (250 ms settle, 2 s
  deadline cap) and the fallback polling interval backs off while
  nothing changes. No continuous scanning exists.
- RGB engine / HID traffic: identical applies are suppressed in
  the core driver by wire signature (effect, scaled colour,
  selection, LED counts, header colours, topology). Restore and
  Check Again always send for real; any failure clears the
  remembered state; open failure stops with no automatic retry
  (motherboard safety unchanged). Firmware effects remain the
  default hardware-side path; direct frames are bulk packets as
  before and now also suppressed when unchanged.
- RAM / allocations: identification lookup is a sorted-vector
  binary search instead of a 494-record linear scan; duplicate
  checks at database load are hash sets instead of O(n^2);
  detection matching uses a present-set; JSON string/number
  parsing avoids per-character appends and per-number allocation;
  the logger shares one line allocation between ring and queue;
  the UI activity log is a bounded deque instead of vector
  erase-from-front; GDI object growth is bounded.
- Threads / I/O: exactly one controlled logger worker thread,
  started only when a log file is set, with a bounded queue,
  error priority, drain-or-cancel shutdown and idempotent stop.
  UI and hardware communication stay on the UI thread by design
  (single-thread affinity of the safety core); no uncontrolled
  thread creation anywhere.
- Logging / storage: async bounded logging with rotation
  (5 MB + one `.1` file) for both core and UI messages; repeated
  disk writes batched per queue drain; no redundant hardware
  state is stored.
- Startup / background: nothing new runs in the background; no
  startup tasks are added by the app or installer (all optional,
  default off, per-user, no admin); profile list loads only when
  the profile panel opens; the research catalog is never loaded
  by the shipped app.
- Binary size: MinGW Release builds use function/data sections,
  `--gc-sections` and symbol stripping.

## Tests

758 checks total (712 before + 46 new optimization checks:
duplicate suppression, unchanged colour, adaptive polling and
debounce, logger cancellation/bounds, single-enumeration
scan/probe, bounded growth). CTest 11/11 in Debug and Release,
0 compiler warnings. The optimization suite also passes under
AddressSanitizer + UndefinedBehaviorSanitizer and under
ThreadSanitizer (no leaks, no races reported).

## Still UNVERIFIED

- Real hardware colour, fan light and header behaviour (owner
  present, hardware acceptance checklist).
- Windows idle/active CPU and RAM, startup time, UI frame time,
  HID enumeration cost on the real machine.
- Installer run on Windows (NSIS script unchanged in behaviour:
  licence first, desktop/startup/launch optional and default off,
  per-user, no admin).

## Phase 3 addendum (2026-12-12, same VM method, medians of 3)

Backend registry added; Phase 2 numbers compared, no regression
beyond noise. Raw logs: `phase3/benchmark-run*.log`.

| Measurement | Phase 2 after | Phase 3 | Change |
| --- | ---: | ---: | --- |
| Rainbow frame, 120 LEDs | 0.0030 ms | 0.0026 ms | same/faster (noise) |
| Rainbow frame, 360 LEDs | 0.0083 ms | 0.0079 ms | same/faster (noise) |
| Database load | 4.817 ms | 4.784 ms | unchanged |
| Detection scan, 32 HID | 0.0183 ms | 0.0186 ms | unchanged (noise) |
| Vendor-process match, 300 names | 0.0423 ms | 0.0431 ms | about 2% (catalogue 16 -> 25 apps) |
| Identical static apply x100 writes | 2 | 2 | unchanged |
| RSS after database load | 7948 kB | 7960 kB | about the same |
| RSS at benchmark end | 8324 kB | 8588 kB | registry + benchmark code resident |
| Backend registry build (43 backends, once) | — | 0.138 ms | new, one-time |
| Registry find + identify | — | 0.34 us per pair | new |
| Command authorisation | — | about 7 ns | new |
| Backend status page build | — | about 0.04 ms | new |
| SHA-256, 1 KiB | — | about 8.2 us | new, policy checks only |

Tests: 972 checks (758 + 214 Phase 3), ctest 12/12 Debug and
Release. Windows and real-hardware numbers remain UNVERIFIED.

## v0.12.0 UI/UX hardening - before/after (2026-12-12)

Same benchmark_core, Release, Linux VM, medians of 3 runs.
Raw logs: uiux/benchmark-before.log, uiux/benchmark-after.log.
Windows numbers remain UNVERIFIED; no PC test was done.

| Measurement | Before (0.11.0) | After (0.12.0) | Change |
| --- | ---: | ---: | --- |
| Rainbow frame, 360 LEDs | 0.0080 ms | 0.0080 ms | unchanged |
| Database load | 4.977 ms | 4.789 ms | within noise |
| RSS after database load | 8036 kB | 8060 kB | unchanged |
| Idle CPU (500 ms wait) | 0.01% | 0.01% | unchanged |
| Logger 20,000 lines caller | 11.769 ms | 11.652 ms | unchanged |

No performance regression from the UI/UX additions; duplicate
colour writes are skipped by the tested ui_ux decision helper and
the existing driver wire-signature suppression.
