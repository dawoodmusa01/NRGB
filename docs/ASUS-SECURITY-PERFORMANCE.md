# N/RGB — ASUS support: security, performance and UI audit

Last updated: 2026-12-12 · Version 0.10.0 · Owner: Musa01

Copyright © 2026 Dawood Musa. All rights reserved.

Scope: audit of the code as it exists on 2026-12-12, for the ASUS
universal-support work. Every claim below names the file/function
it was read from. Anything not found in code is listed as a gap,
not assumed. No code was changed for this audit. SDK licensing is
covered separately in `docs/ASUS-SDK-LICENSING.md` (verdict: no
SDK bundled, verified HID protocol only).

## 1. Conflict detection (Armoury Crate / Aura and others)

What exists:

- A vendor catalogue in `cpp/src/conflict.cpp`
  (`vendorAppCatalogue()`), including "Armoury Crate"
  (processes `ArmouryCrate`, `ArmouryCrate.Service`; service
  `ArmouryCrateService`) and "ASUS Aura Services" (processes
  `LightingService`, `AuraService`; service `LightingService`),
  plus the other brands and MSI Afterburner/RTSS as non-RGB
  companion apps that are never treated as a conflict
  (`isCompanionApp()`, `ConflictVerdict::CompanionAppNotConflict`).
- Decision logic in `cpp/src/conflict.cpp`:
  `matchVendorProcesses()`, `assessOwnershipProbe()`,
  `evidenceFromFacts()`, `ConflictManager::observe()`. Running
  vendor software alone is **not** a conflict
  (`RunningOnlyNotConflict`). Only exclusive-access evidence
  (Win32 sharing violation 32 / access denied 5, via
  `isExclusiveAccessErrorText()`) or a backend vendor-owned report
  is a real conflict; unknown ownership is read-only/safe mode;
  an incomplete probe can never produce "verified free".
- Platform wiring in `cpp/app/win32_main.cpp`:
  `enumerateProcessNames()` (Toolhelp32 snapshot, names only —
  no process is opened, stopped or terminated; incomplete
  enumeration sets `complete=false`) and `scanAndProbe()`, which
  feeds real facts into `ConflictManager::observe()` and
  `SelectionManager::assessOwnershipWithFacts()`. The status line
  says plainly when a vendor app is running but is not a conflict,
  and when safe mode is active and why. Vendor apps are never
  closed by N/RGB; there is no termination code path.
- Safe mode is per-device (`SelectionManager` safe modes,
  `cpp/include/urgb/selection.hpp`); a motherboard-critical fault
  halts all control (`SafetySupervisor` in `cpp/src/safety.cpp`,
  `reportIssue()` / `mayCommand()` / `resetByUser()`). There is
  no automatic retry and no auto-resume: safe mode clears only on
  a user Check Again with verified-free evidence
  (`checkAgain()` / `checkAgainWithFacts()`), the device stays
  deselected, and a halt needs the manual Reset control action.

Gaps:

- **C1 — Conflict is only re-evaluated at scan time.**
  `scanAndProbe()` runs at startup, on Check Again, and on a
  debounced `WM_DEVICECHANGE` (only while the window is visible;
  see P3). If Armoury Crate / Lighting Service starts *after*
  N/RGB has taken control, nothing re-checks ownership before the
  next `applyCurrent()` (`cpp/app/win32_main.cpp`) — it checks
  halt/safe-mode state, but does not re-scan processes or
  ownership. Two controllers can therefore fight until the next
  manual check or a write fails.
- **C2 — Services are catalogued but never enumerated.**
  The catalogue lists Windows service names, but
  `enumerateProcessNames()` only lists processes; no Service
  Control Manager query exists in `cpp/app/`. A service whose
  process name differs from the catalogue process names (for
  example a service hosted under a generic host process) would be
  missed. `VendorProcessMatch::serviceName` can only match a
  *process* whose name equals a service name.
- **C3 — Exclusive-access evidence is weak by construction.**
  `WinHidTransport::open()` in `cpp/src/hid_transport_win.cpp`
  opens with `FILE_SHARE_READ | FILE_SHARE_WRITE`, so a vendor
  service holding the same HID interface normally does **not**
  produce a sharing violation. In practice the evidence will
  usually be "vendor app running + probe responded" (not a
  conflict, control proceeds) or "probe did not respond"
  (unknown ownership, safe mode). That is a deliberate
  coexist-don't-fight posture, but it should be documented as
  such: N/RGB cannot prove the vendor stack is not also writing.
- **C4 — Only the first RGB vendor app is surfaced.**
  `assessOwnershipProbe()` reports one `primaryApplication`;
  the UI status line names that one app even if several are
  running.

## 2. Privilege model: standard user, no driver, no service

What exists:

- The shipped path is user-mode HID only:
  `createPlatformHidTransport()` / `WinHidTransport` in
  `cpp/src/hid_transport_win.cpp` (SetupAPI + `hid.dll`), opened
  with `GENERIC_READ | GENERIC_WRITE`, overlapped I/O, 2 s write
  timeout, partial writes treated as failure, read timeout not
  treated as an error. No kernel driver, no Windows service, no
  SMBus/RAM access, no vendor DLL anywhere in `cpp/` or
  `installer/` (searched 2026-12-12).
- Installers are per-user with no elevation:
  `installer/NRGB.nsi` (`RequestExecutionLevel user`,
  `%LOCALAPPDATA%\Programs\NRGB`) and `installer/NRGB.iss`
  (`PrivilegesRequired=lowest`). No `requestedExecutionLevel`
  elevation manifest was found in `cpp/app/*.rc`, so the EXE runs
  as the invoking (standard) user.
- DLL sideloading hardening in `WinMain`
  (`cpp/app/win32_main.cpp`):
  `SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR |
  LOAD_LIBRARY_SEARCH_SYSTEM32)`, and the one runtime load
  (`comdlg32.dll` for file dialogs) uses
  `LoadLibraryExA(..., LOAD_LIBRARY_SEARCH_SYSTEM32)`.
- Policy gates in `cpp/src/security.cpp` /
  `cpp/include/urgb/security.hpp`: `evaluateLibraryLoad()`,
  `evaluatePluginLoad()`, `evaluateUpdatePackage()` (absolute
  path inside install dir or System32, signature and/or pinned
  SHA-256, HTTPS + user-initiated for updates),
  `isSafeFileName()`, `isPathWithinDirectory()`,
  `validateBoundedText()`, in-tree SHA-256. N/RGB is offline and
  has no updater or plugin loader.
- Single instance via `Local\NRGBSingleInstance` mutex in
  `WinMain`, so two copies cannot command the same controller.

Gaps / residual risks:

- **S1 — Application directory is still a DLL search location.**
  `LOAD_LIBRARY_SEARCH_APPLICATION_DIR` is included, and the
  per-user install folder is user-writable (settings are saved
  beside the EXE by design). A DLL planted beside `NRGB.exe`
  with a system DLL name could still be picked up for implicit
  imports. This is the standard per-user-install trade-off, but
  it is not zero risk and should stay documented.
- **S2 — Security policy gates are not wired to the one real
  load.** `evaluateLibraryLoad()` has no caller in `cpp/app/`;
  the `comdlg32.dll` load is safe by construction (System32
  only), but the policy layer is currently test/policy code, not
  an enforced chokepoint. Any future load must be routed through
  it.
- **S3 — Settings beside the EXE assume a writable folder.**
  In a read-only location (for example a portable copy under
  Program Files) saving fails; the error is surfaced honestly
  (`saveSettings()` in `cpp/app/win32_main.cpp`), but there is no
  fallback to a per-user data directory.

## 3. Performance and threading

What exists:

- **Duplicate-command suppression, two layers.**
  UI layer: `applySignature()` / `g_lastAppliedSig` in
  `applyCurrent()` (`cpp/app/win32_main.cpp`) skips an identical
  apply. Driver layer: `AuraDriver::wireSignature()` and
  `lastSentSignature_` in `cpp/src/aura_driver.cpp` suppress an
  identical wire command (effect, scaled colour, selection, LED
  counts, header colours, topology); any failure, LED-count or
  header-colour change clears the remembered signature; restore
  and explicit re-check always send for real.
- **Throttled applies.** `scheduleApply()` coalesces slider /
  colour drags (160 ms for firmware effects; Direct mode capped
  by `directFps()`, 1–60 fps from the speed slider). Firmware
  effects run on the controller, so the PC sends one command,
  not a frame stream.
- **One enumeration per check.** `scanAndProbe()` enumerates HID
  interfaces once and shares the list between detection and the
  controller probe; the probed device path is cached so applies
  do not re-enumerate. Process scanning keeps only catalogue
  names (`enumerateProcessNames()`).
- **Event-driven detection, no continuous scanning.**
  `WM_DEVICECHANGE` with adaptive debounce (250 ms settle, 2 s
  deadline cap, `AdaptivePollPolicy`); animation timer stops
  when toggles settle; hover repaints only the changed rects;
  GDI brush/pen growth is bounded (stock DC brush/pen, capped
  wide-pen cache in `penFor()`).
- **Async logging only.** Exactly one worker thread exists in
  the whole app: the bounded async logger
  (`cpp/src/logger.cpp`, 1024-line queue, rotation-capped,
  error lines are a sync barrier, dropped info lines counted).
  UI and hardware I/O are deliberately single-threaded.
- Measured numbers (Linux VM simulation, medians of 3;
  `docs/BENCHMARK-REPORT.md`): identical static apply ×100 went
  from 200 writes / 100 enumerations / 100 opens to 2 / 1 / 1;
  vendor-process match (300 names) about 0.042 ms; detection
  scan about 0.018 ms; idle CPU about 0.01% of one core; RSS
  about 8 MB. **All Windows / real-hardware numbers remain
  UNVERIFIED** until measured on the owner's PC.

Gaps:

- **P1 — Hardware I/O is synchronous on the UI thread.**
  `applyCurrent()`, `restoreChannels()` and `scanAndProbe()`
  run on the window thread. A slow HID write can block the UI
  for up to the 2 s write timeout in
  `WinHidSession::writeReport()`, and a full scan (enumeration +
  probe + process snapshot) blocks painting and input for its
  whole duration. There is no worker thread, cancellation, or
  progress state for hardware operations (the `g_checking` flag
  only guards re-entry). This is the main responsiveness risk on
  a misbehaving controller or a machine with many HID devices.
- **P2 — No periodic ownership or health re-check.** See C1.
  The polling-interval setting and `gameGuardPolicy()`
  (`cpp/include/urgb/game_guard.hpp`) exist as policy, but the
  Win32 app does not run a periodic fallback timer that
  re-scans; detection is startup + Check Again + device-change
  events only.
- **P3 — Device-change re-check is skipped while hidden.**
  The `TIMER_DEVICE` handler in `cpp/app/win32_main.cpp` runs
  `checkAgain()` only `if (IsWindowVisible(h) ...)`. Hot-plug
  or vendor-app changes while minimised to tray are not picked
  up until the window is shown and the user checks again.
- **P4 — Direct mode frame cost is per-apply synchronous.**
  At high Direct fps each frame is a blocking HID write on the
  UI thread; duplicate suppression helps only when the frame is
  unchanged. A dropped/coalesced-frame policy (latest frame
  wins, never queue stale frames) is not implemented.

## 4. UI audit: model, zones, compatibility, effects

Audited: `cpp/src/ui_model.cpp` (+ `cpp/include/urgb/ui_model.hpp`),
`cpp/src/pages.cpp` (+ `cpp/include/urgb/pages.hpp`),
`cpp/app/win32_main.cpp` (shipped Win32 UI), `cpp/app/ui_main.cpp`
(Qt UI). Summary first, then exact gaps.

What is correct today:

- Only actually detected devices become rows
  (`visibleOnScreen()` in `cpp/src/ui_model.cpp`; RAM and unknown
  hardware never shown). ARGB header rows are exactly as many as
  the probe found (`buildNrgbDashboard()`), each with its own
  toggle; header occupancy is honestly labelled unknown
  ("5V ARGB - Fan or strip unknown" in `rebuildRows()`).
- The shipped effect picker shows only driver-implemented
  effects: `effectOrder()` filtered by `findAuraEffect()` in
  `cpp/app/win32_main.cpp` (draw, hover and click paths all
  filter), and the same filter in `cpp/app/ui_main.cpp`. All 16
  `auraEffects()` entries (`cpp/src/aura_driver.cpp`) are
  reachable, none invented.
- RGB ON is claimed only on real control-active state
  (`NrgbDeviceRow::rgbOn`), toggles are disabled in safe
  mode/halt, and the About page shows honest aggregate backend
  counts, the 5V/12V separation line, and "No vendor SDK DLL is
  bundled" (`drawAbout`-equivalent block in
  `cpp/app/win32_main.cpp`, backend-counts section).

Gaps (exact file/function, for the fixing agent):

- **U1 — Motherboard model is never shown, and the stored model
  is hard-coded.** `genericDisplayName()` and
  `buildNrgbDashboard()` in `cpp/src/ui_model.cpp` deliberately
  show only "Motherboard"; no SMBIOS/baseboard read exists
  anywhere in `cpp/`. Meanwhile `embeddedMotherboard()` in
  `cpp/app/win32_main.cpp` (and the copy in
  `cpp/app/ui_main.cpp`) hard-codes the model string for
  controller `0B05:19AF`. For universal ASUS support the same
  controller PID appears on many boards, so the database/log
  model will be wrong on other machines, and the user cannot
  confirm which board N/RGB thinks it found. Fix needs a product
  decision first (the generic-name-only rule is recorded in
  `cpp/include/urgb/ui_model.hpp`), then a real model source
  (SMBIOS Type 2 via `GetSystemFirmwareTable`) shown as e.g.
  "Motherboard — <model>", with the embedded record's model
  demoted to a fallback label for the controller, not the board.
- **U2 — 12V RGB zones are probed but invisible.**
  `AuraProbeResult::rgbHeaders` is filled by the probe
  (`cpp/src/aura_driver.cpp`) but has no consumer in
  `cpp/app/`, `cpp/src/ui_model.cpp` or `cpp/src/pages.cpp`.
  A board's 12V headers neither appear as zones nor are labelled
  detected-only/unsupported, so a user with a 12V strip sees
  nothing and no explanation. `DeviceRecord::zoneCount` is
  likewise hard-coded (`d.zoneCount = 4` in
  `embeddedMotherboard()`) and unused by the UI; zone truth
  should come from the probe (onboard LEDs + ARGB headers + 12V
  headers), not a constant.
- **U3 — Onboard zone row exists even with no onboard LEDs.**
  `AuraDriver::channels()` always emits the `onboard` channel;
  `buildUiModel()` includes it as a zone, and `rebuildRows()`
  shows the Motherboard row with the toggle disabled and
  "No onboard lights detected" when `mainboardLeds <= 0`. That
  is honest but inconsistent with the "only detected zones"
  rule applied to headers; decide one behaviour (hide the zone,
  keep the device row with status) and apply it in
  `channels()`/`buildNrgbDashboard()`.
- **U4 — Per-device compatibility status is computed, then
  thrown away in the shipped UI.** `buildNrgbDashboard()` fills
  `NrgbDeviceRow::statusText`, `note` and the safe-mode fields,
  but `rebuildRows()` in `cpp/app/win32_main.cpp` ignores them
  and hard-codes subtitles per category. Consequences: the
  motherboard's PARTIALLY SUPPORTED status is never displayed;
  safe mode and global halt share one subtitle ("Control
  stopped for safety"), losing the reason/restoration detail the
  model already carries; keyboard/mouse text is duplicated
  string literals instead of the model's status. The Qt UI
  (`cpp/app/ui_main.cpp`) does use `row.safeModeTitle`, so the
  two UIs already disagree.
- **U5 — Compatibility/backend pages exist but are not wired
  into either app.** `buildCompatibilityPage()` and
  `buildBackendStatusPage()` in `cpp/src/pages.cpp` have no
  caller in `cpp/app/` (only tests and the benchmark). The
  per-backend honest labels (SUPPORTED / PARTIALLY SUPPORTED /
  DETECTED ONLY / UNKNOWN, protocol and SDK text, voltage
  legend) therefore never reach the user; only aggregate counts
  on the About page do. For universal support this page is the
  place a user checks "is my board supported?" — it needs a
  rendered home in the shipped UI.
- **U6 — Effect lists outside the picker are not
  device-derived.** `buildNrgbDashboard()` hard-codes
  `dash.effects` to 9 names (missing 7 driver effects) with no
  relation to the selected device's verified record;
  `buildLightingPage()` in `cpp/src/pages.cpp` copies that list
  verbatim. Worse, `buildEffectsPage()` iterates the generic
  `effectCatalogue()` in `cpp/src/effects.cpp` (15 names
  including `color-cycle`, `gradient`, `flash`, `strobe`,
  `pulse`, `meteor`, `reactive`, `temperature`, `custom` —
  none implemented by the Aura driver) and merely annotates
  `supportedDeviceCount`, without filtering. If either model is
  wired to a screen as-is, unsupported effects will be shown.
  The picker in the shipped apps is correct only because it
  bypasses these models and filters `effectOrder()` through
  `findAuraEffect()`. Fix: derive every effect list from the
  selected device's verified record ∩ driver table, in one
  place, and delete or filter the catalogue-based page.
- **U7 — Effects are not scoped to the selected device.**
  The picker always offers the motherboard effect list, even
  when nothing is ticked (apply then refuses with a status
  message) — acceptable today because only the motherboard is
  controllable, but it will mislead as soon as a second
  controllable ASUS device type exists. The model has no
  per-device effect list to scope by (see U6).
- **U8 — Per-header colour is implemented but unreachable.**
  `AuraDriver::setHeaderColor()` / `headerColor()` exist and
  ride the wire signature, but neither app calls them; there is
  no per-zone colour UI. Either expose it per header row or
  record it as a deliberate non-goal so it is not mistaken for
  shipped behaviour.
- **U9 — LED-count stepper can claim a count the driver
  refused.** `changeLedCount()` in `cpp/app/win32_main.cpp`
  clamps to a hard-coded 1–120 and ignores the `bool` return of
  `AuraDriver::setHeaderLedCount()`, which refuses counts above
  the probed per-header ceiling (`headerMaxLeds`). On a header
  whose ceiling is below 120 the UI and saved setting can show
  a count the driver never accepted. `ledCountFor()` also
  defaults to 60 without consulting the probe's configured
  count. Fix: clamp to the probed ceiling and honour the return
  value in the status line.
- **U10 — Detected-but-uncontrollable ASUS controllers vanish.**
  `rebuildRows()` `continue`s on any category other than
  motherboard/argb-header/keyboard/mouse, and
  `visibleOnScreen()` hides `UnknownHardware`. An ASUS board
  whose controller PID is in the identification database but is
  not the verified `0B05:19AF` therefore produces no row at
  all — or worse, the fallback "Motherboard — Controller not
  detected" row — instead of an honest "detected only, not yet
  supported" row. This is the central universal-support UI gap:
  identification must be visible without being dressed up as
  support (the backend labels for this already exist, see U5).
- **U11 — `headersStateText` is built but not rendered in the
  Win32 UI.** `buildNrgbDashboard()` sets "ARGB headers could
  not be detected"; `cpp/app/ui_main.cpp` renders it,
  `cpp/app/win32_main.cpp` does not (the status line covers the
  same fact in different words). Minor, but the two UIs should
  tell the same story from the same model.

## 5. Priority order suggested for fixes

1. U10 + U5 + U4 — make identification and per-device status
   visible and honest in the shipped UI (universal support is
   meaningless if an unsupported ASUS board looks "not
   detected").
2. C1 + P2 — re-check ownership before apply (cheap process
   scan) or on a slow timer, so Armoury Crate starting later
   cannot silently fight N/RGB.
3. U6 — single device-derived effect list; remove the
   catalogue-based fake-effect risk before it gets wired up.
4. U1 + U2 — real board model (after the naming decision) and
   visible 12V zones labelled with their true status.
5. P1 — move scan/apply off the UI thread, or at minimum bound
   and surface blocking time; P3 tray re-check; U9 stepper
   ceiling; C2 service enumeration; S1/S2 documented residuals.
