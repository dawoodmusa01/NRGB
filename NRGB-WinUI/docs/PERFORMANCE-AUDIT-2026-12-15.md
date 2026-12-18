# N/RGB Native 0.1 — Performance audit (measured only)

15 December 2026. Everything numeric below was measured on
this Linux machine by static counting of the source tree, or
is a bound read from the code. **No Windows runtime numbers
exist yet** — CPU, memory, startup time, frame rate and
apply latency on Windows are NOT MEASURED / BLOCKED until
the first Windows build runs on the owner's PC. Targets are
proposed budgets to measure against, not results.

## Static counts (Linux, this tree, 2026-12-15)

| Area | Files | Lines |
|---|---|---|
| Services/*.cs | 16 | 6,097 |
| Models/*.cs | 13 | 3,590 |
| Pages/*.cs | 7 | 7,794 |
| Controls/*.cs | 2 | 796 |
| Views/*.cs | 1 | 526 |

- Timers: 1 `System.Threading.Timer` in Services
  (auto-profile foreground poll, 1 s, only while the
  setting is on, one poll at a time via interlocked guard,
  disposed when the setting turns off / process exits);
  2 `DispatcherQueueTimer` mentions in Pages (Sync debounce)
  and 1 in Views (splash) — UI-slice owned.
- `Task.Run`: 5 sites, all bounded one-shot work (stderr
  drain for the engine session, settings save, atomic write,
  atomic read, log flush). No unbounded task spawning.
- Loops: 7 `while` sites; the engine reply reader is
  size-bounded (4 Mi-char frame cap, incremental scan, not
  quadratic), stderr drain is line-capped (512 chars) with a
  50-line ring, log ring dequeue is capped at 500.
- Subscriptions: 8 `StateChanged +=` sites, each page
  unsubscribes on Unloaded, MainWindow on Closed,
  SettingsStore is process-lifetime by design. Rendering
  subscriptions in Controls/Views each have a matching
  unsubscribe. Tray handlers now unsubscribe in `Remove()`.
- Allocations: 91 `.ToList()` / 42 `new List` sites across
  the tree, mostly per-detect/per-apply (user-paced), not
  per-frame in Services/Models. Preview-frame allocation is
  Controls-owned (outside this slice).
- Semaphores: 5 (engine channel, engine start, log flush,
  operation queue, page helper) — each single-owner.
- Process starts: exactly 1 site (our own neuro-engine.exe).
- Bundled payload on disk here: `neuro-engine.exe`
  2,102,272 bytes, `device-database.json` 510,922 bytes,
  `Assets/icon.ico` 40,798 bytes. Publish-folder size on
  Windows is NOT MEASURED (self-contained Windows App SDK;
  earlier estimate 50–80 MB remains an estimate).

## Bounds that keep work finite

Operation queue ≤ 8 pending; engine command frame ≤ 64 Ki
chars, reply ≤ 4 Mi chars; diagnostics ring 500 entries,
entry ≤ 1,024 chars, file 512 KiB × 3 generations; stderr
tail 50 lines; detect inventory caps (drivers/devices 256,
headers/channels 64, effects 128); profiles ≤ 256;
favourites/history 12, palettes 8; draft history 50;
quarantine copies 5; documents ≤ 1 MiB; update package
≤ 2 GiB refused before hashing. Event-driven design: no
polling except the opt-in auto-profile timer; state changes
push via `StateChanged`; engine replies are awaited, not
polled.

## Fixes in this slice

Compiled normalisation regex (was constructed per call);
backup parse-check no longer loads an oversize file whole;
log flush requeues bounded entries on write failure instead
of losing them; queue bounds + owner label; throwing state
subscribers isolated.

## Known costs / risks (not measured)

Auto-profile poll wakes once per second and opens a
`Process` handle per poll while enabled (disposed each
poll). `EnabledChannels` allocates a small list per call;
callers are user-paced. Detect catalogue parsing is bounded
but allocates per detect. Preview rendering cost is
Controls-owned. None of these is claimed fast or slow
without a Windows measurement.

## Baselines / targets to measure on Windows (NOT RUN)

Record on the owner's PC, Release build, wired, idle
desktop: cold start to interactive, warm start, idle CPU
(5 min, tray + window), working set idle/Studio, apply
round-trip (click to confirmed), detect round-trip,
preview frame time at 60 Hz with Low CPU on/off, publish
folder size. Proposed budgets: cold start ≤ 3 s to splash
dismissal excluding the deliberate 3.5 s splash minimum,
idle CPU < 1% with auto-profile off, no unbounded growth
over a 1-hour soak. Until measured: BLOCKED / NOT VERIFIED.
