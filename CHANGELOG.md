# N/RGB — Changelog

Every version states the truth: what has been verified, and what is
still pending. Mock/unit tests are not proof of hardware
compatibility.

## [1.3.0] - 2026-12-13
- Razer Chroma keyboard/mouse/headset/mousepad: COMPATIBLE via the
  official Chroma SDK REST driver (Synapse + Chroma Connect must be
  running; static colour + off; BGR colour order; loopback-only
  hardened HTTP client). Physical test pending, never VERIFIED yet.
- Corsair Vengeance RGB Pro RAM: CMW part-number classification
  fixed; COMPATIBLE via official iCUE SDK path (iCUE + SDK enabled +
  Corsair DLL required, not bundled). Apply refuses cleanly until
  SDK headers/licence are verified and a physical test passes.
- HP OMEN keyboard: DETECTED ONLY. HP publishes no OMEN RGB SDK;
  identification family + OMEN Gaming Hub / Light Studio conflict
  detection added, no command sent, no PID guessed.
- ASUS PRIME X570 family stays COMPATIBLE (profiles from ASUS
  specs, control disabled until physical test).
- Peripheral hub: Keyboard, Mouse and Headphones in one card with
  Active state; click expands the list inside the card (sync state,
  status, Apply colour). No fake per-device toggle.
- Storage optimization: final ZIP carries the installer + source
  once (no portable duplicate of the same payload).
- Tests: backend ctest 20/20 (sdk driver checks included),
  frontend npm tests pass, typecheck passes. Windows hardware
  tests for Razer/Corsair/X570/OMEN still pending on owner PCs.

## [1.1.0] - 2026-12-13
- Streaming lighting engine: animated effects render in software
  and stream EC40 direct frames at ~20 fps (worker thread, latest
  frame wins, stop on off/static/firmware/restore/detect/release/
  sleep/EOF/conflict/halt, HID error = stop + safety halt, no
  EC3F while streaming). Fixes the frozen/identical multi-colour
  effects and fake speed slider; brightness/saturation/
  illumination reach the wire on every effect except music.
  Distinct Wave/Comet/Gradient/Color Cycle/Custom Rainbow/
  Multi-colour/per-LED renderers, rainbow tiled per fan,
  calibrated swatches (purple #a020f0), HSV shortest-hue gradients.
- Universal engine: independent ASUS/MSI/Gigabyte/ASRock/Colorful
  adapters (only ASUS 0B05:19AF VERIFIED/controllable), PRIME
  X570-P, X570-P/CSM, X570-PRO, X570-PRO/CSM board profiles
  COMPATIBLE (physical test NOT VERIFIED), automatic protocol
  engine (HID > verified SMBus > licensed SDK > detection only,
  no blind SMBus writes), safety manager (unknown = READ-ONLY /
  SAFE MODE, vendor apps never terminated), roadmap P1-P10.
  Compatibility statuses are exactly five everywhere: VERIFIED /
  COMPATIBLE / DETECTED ONLY / UNSUPPORTED / NOT VERIFIED.
- GPU: real read-only detection (SetupAPI); EVGA GeForce GTX 960
  shows in dynamic compatibility as DETECTED ONLY — most GTX 960
  models have no addressable RGB and no safe/official lighting
  protocol is verified, so no GPU command is sent.
- Frontend: effect controls matrix, animated sidebar preview with
  truthful caption, applied-snapshot deselect-restore union,
  custom titlebar with native buttons/snap, bolder icon, memo +
  lazy secondary pages, dead deps pruned, stdout cap, maximum
  compression. WebView2 host NOT BUILT / NOT MEASURED (no SDK in
  this environment); Electron ~226 MB of 227.7 MB total on the
  owner's PC, 100 MB not claimed. Windows RAM/CPU/startup/apply
  NOT MEASURED. Streamed effects NOT VERIFIED on hardware yet.

## [1.0.1] - 2026-12-13
- Owner hardware-verified on the TUF B850M-E WIFI (0B05:19AF,
  3 ARGB headers x 60 LED, onboard 0): lights, colours, Static,
  Breathing, brightness and speed work, except two bugs, both
  fixed backend-side here. (1) Brightness did nothing on
  multi-colour effects (Rainbow, Spectrum Cycle, Wave, ...):
  EC35 carries no brightness byte and firmware-colour modes ignore
  the EC36 colour slot, so brightness never reached the wire
  (single-colour effects dimmed because their EC36 colour is
  scaled). Now every multi-colour mode at brightness 100 stays the
  animated firmware mode, and below 100 renders as a
  brightness-scaled direct frame (per-LED rainbow gradient;
  red-pulse as static scaled red) on exactly the selected
  channels. Honest limitation: the dimmed frame is static -- it
  does not animate and speed does not apply below 100, because
  this backend applies once and never streams.
  getEffects brightnessApplies is now true for every effect
  except off. (2) Master lighting toggle off did not turn lights
  off: backend apply effect "off" already sends the real off
  command (EC35 mode 0x00 + zero EC36 colour, selected channels
  only, exits direct streaming too), but the toggle was calling
  restore, which is firmware-default rainbow by design and is not
  off. Backend bookkeeping now also treats off like restore for
  status (channels no longer report applied/synced or
  controlActive while off; the response still lists the channels
  that received the off command). Frontend must send apply
  {"effect":"off"} on toggle-off, never restore; deselect-restore
  is unchanged. Tests: new checks in nrgb_backend_tests (87/87;
  rainbow frame scaling, every multi-colour mode dimmed at 40%,
  firmware mode kept at 100, off packet shape after rainbow and
  after direct) and one capability assertion updated in
  nrgb_simulation_tests; ctest 17/17. Dimmed-frame look and the
  toggle-off path still need the owner's retest on the PC.
  (3) Red looked pink: backend colour order was checked packet by
  packet and is R,G,B in both EC36 and EC40, brightness scaling is
  uniform per channel (0 stays 0), and there is no gamma or
  blending in the colour path -- pure red #FF0000 now has a test
  proving exactly one non-zero colour byte in the EC36 packet
  (and R-only LEDs in a direct frame, 128,0,0 at 50%). The EC36
  packet also no longer fills every colour slot with the zone
  colour; only the masked slot carries colour, the rest are zero.
  The pink itself matches the UI "Red" swatch value #ff3b5c
  (green 59 and blue 92 already mixed in before the backend sees
  it), so the swatch value is a frontend fix to a true red; the
  backend channel order was deliberately not swapped, which would
  have broken the colours the owner already verified.
- Backend audit fixes, design/protocol unchanged (protocol 1.0):
  no phantom onboard zone — AuraDriver::channels() lists onboard
  only when a discovered probe counted mainboard LEDs (0 onboard
  LEDs = ARGB headers only, matching controllableChannels), and
  the driver default selection is empty instead of "onboard".
  12V RGB is detected-only in the ASUS header-command gate too:
  a counted 12V header no longer authorizes a 12V command.
  Packet safety: EC35 mode channel range-checked (no -1 wrap),
  argb5 cannot alias the onboard direct channel, an unprobed
  header has no effect channel, and every packet is built and
  validated before the device opens — a direct frame failure or
  an EC36 colour slot beyond the 16-bit mask now refuses with
  nothing sent instead of a partial write or silent skip
  reported as success. Implausible probe topology lists no
  controllable channels. Tests: backend ctest 17/17 (new audit
  checks in nrgb_backend_tests; two older assertions tightened
  to the stricter truth). Physical fan colour still NOT
  VERIFIED — no PC test and no colour command were done for
  this build; owner Apply test pending.

## [1.0.0] - 2026-12-13
- Final packaged build, design unchanged. Version synchronized to
  1.0.0 (VERSION file, Electron package/lockfile, backend, resource
  files, installer, current docs; historical notes keep their
  versions). Backend protocol 1.0: existing ping/detect/apply/
  restore/custom-apply/profile operations unchanged, plus read-only
  getCapabilities/getDevices/getEffects/getStatus/getConflicts and
  releaseOwnership (local state only, no lighting command, halt/
  safe-mode never cleared); ping/detect report protocolVersion and
  the operations list. Vendor SDK research + adapter status merged
  from the supplied 0.14.3/0.15.0-src zip into
  docs/VENDOR-SDK-RESEARCH.md and docs/ADAPTER-STATUS.md (ASUS SDK
  service/licence caveat explicit, no SDK bundled, no new support
  claim), plus docs/SDK-ALTERNATIVE.md in plain language. That
  zip's no-write stub backend was not adopted (regression); the
  real editable backend source now ships with the project so the
  backend binary is reproducible from source. Windows build
  scripts added (build-windows.ps1); NSIS installer remains a
  Windows-side build (Linux electron-builder NSIS needs wine32).
  ASUS-only truth, RAM detected-only/grey and all safety rules
  unchanged. Physical colour UNVERIFIED - no PC test and no colour
  command were done for this build; owner Apply test pending.

## [0.14.2] - 2026-12-13
- Safety/confirmation merge, design unchanged and all v0.14.1
  settings/profiles/custom-apply/vendors/12V/RAM-brand work kept:
  backend detect now reports explicit `controllableChannels` plus
  per-header `controllable`/`status` (only on a verified identity
  probe, never in safe mode or halted; onboard only when mainboard
  LEDs were counted), and the Electron UI enables motherboard/ARGB
  control only from that explicit capability, not detection alone.
  Apply/restore/custom-apply/profile-apply `ok:true` with no
  confirmed channel is a clear failure, never a false "Synced";
  only requested channels count, duplicates removed. `app://`
  path containment uses `path.relative`. RAM/peripherals stay grey,
  ASUS-only truth unchanged. Real Windows run and fan colour still
  UNVERIFIED.

## [0.14.1] - 2026-12-13
- Real-Windows screenshot fixes, design unchanged: the UI now fills
  the whole window at any size and scales dynamically (the
  supersampled canvas was stretched from the wrong source rect, so
  the UI sat at half size in the top-left with black around it and
  mouse clicks landed at twice the intended point, which broke
  sidebar navigation). Clip regions now use device coordinates, so
  the selected sidebar item gradient and the wave layer actually
  draw. Sidebar pages (Home, Sync Center, Lighting Studio,
  Compatibility, Settings, About) all open on click with a clear
  active highlight. HID enumeration falls back to VID/PID from the
  device path and the AURA probe tries the controller's other
  interfaces with the same firmware/config identity check, so a
  missing usage report no longer reads as "not detected".
  ASUS-only truth, RAM detected-only/grey and all safety rules
  unchanged. Real Windows run and fan colour still UNVERIFIED.

## [0.14.0] - 2026-12-13
- v0 dashboard fidelity pass (Win32, Qt and layout render): big
  italic N/RGB logo with "Unified lighting control" tagline (purple
  logo box removed), purple sine-wave layer above an honest sync
  status box (selected/supported count, v0.14.0 test build - no
  invented version), "Overview of every connected lighting device."
  subtitle with the small ASUS-only line kept, small glowing LED
  squares with reflections, plain purple device icons with accent
  bars and chevrons, Lighting Studio with wand icon, full-width
  effect dropdown, Colour note, small colour circles with white
  selected ring, icon sliders and gradient Apply button, "Device
  Zones" rows with purple icon tiles. Animation: smooth LED flow,
  toggle slide, dropdown fade/slide, card hover lift/glow, page
  transition, smoothed slider knob, pulsing status dots; frames
  only run while something animates (idle CPU), double-buffered
  painting, letterboxed scaling on resize. Status stays honest:
  Supported/Synced only where a real write succeeded, RAM and
  peripherals grey and detected-only/not supported.
- Design rebuild (Dawood supplied design, index.html): the old UI
  was removed completely and the Win32 and Qt interfaces were
  written fresh on that design only - sidebar (Home, Sync Center,
  Lighting Studio, Compatibility, Settings, About), Dashboard with
  Master lighting, animated 36-LED live preview strip (same effect
  engine as the design: rainbow, static, breathing, color cycle,
  comet, strobe), four device cards (Motherboard, ARGB Headers,
  RAM, Peripherals) with unsupported devices greyed out and their
  toggles disabled, Lighting Studio (effect, colour swatches and
  custom colour, brightness, speed, zones, Apply), page/toggle/
  slider/dropdown/toast animation. Honest statuses unchanged: ASUS
  motherboards only for now, other motherboards coming soon, RAM
  DETECTED ONLY with control pending verification, no fake
  compatibility, no commands to unsupported devices.
- Universal RGB Ecosystem stage on the v0.13.0 base: central
  synchronization engine (global sync, custom groups, RAM+motherboard,
  fans+strips, all-supported, pause/resume, shared timeline phase,
  LED-count position mapping, known-latency compensation, failed-device
  isolation), advanced effects catalogue (Static, Rainbow, Breathing,
  Color Cycle, Wave, Pulse, Spectrum, Gradient, Color Transition,
  Comet, Custom) with per-device capability mapping and disclosed
  approximations, custom effect designer (colour stops, gradient,
  preview, save/rename/duplicate/delete), device intelligence records
  (VERIFIED/COMPATIBLE/DETECTED ONLY/UNSUPPORTED/CONFLICT/NOT
  CONNECTED), conflict manager summaries with safe recovery (vendor
  software is never terminated), Gaming/Movie/Work/Idle profile
  presets, and Dashboard/Lighting Studio/Sync Center/Compatibility
  Center UI section model. New ecosystem test suite; ctest 16/16.
- Honesty unchanged: motherboard control is ASUS only (other
  motherboards coming soon), RAM status unchanged (CORSAIR COMPATIBLE
  via iCUE, most DETECTED ONLY, Crucial/KLEVV UNSUPPORTED, nothing
  VERIFIED), no unsafe SMBus/I2C write, no unknown-hardware write,
  no fake synchronization. No PC test, no colour command; physical
  hardware verification still pending.

## [0.13.0] - 2026-12-13
- Universal RGB RAM support stage: modular backends for G.SKILL,
  CORSAIR, Kingston, ADATA, TEAMGROUP, Crucial, GeIL, Patriot,
  KLEVV and Other; real SMBIOS Type 17 per-DIMM detection on
  Windows; RAM dashboard rows with honest status. CORSAIR
  COMPATIBLE via the official iCUE SDK path (iCUE required, SDK not
  bundled); G.SKILL/Kingston/ADATA/TEAMGROUP/GeIL/Patriot DETECTED
  ONLY; Crucial/KLEVV UNSUPPORTED; nothing VERIFIED, no physical
  RAM test yet. No SMBus/I2C register write exists: physical RAM
  applies are refused with a clear reason until a protocol is
  verified and physically tested. New RAM test suite.
- Wording clarified everywhere (README, app dashboard and About,
  docs, portable README): Currently works with ASUS motherboards only. Support for other motherboards is coming soon.

## [0.12.0] - 2026-12-12
- UI/UX + performance hardening from the stage-1 UI zip (based on
  0.10.0; only its truthfulness labels were taken): App Running,
  Selected channels / devices, LED count (manual) with tooltips.
  Colour preset swatches, HEX/RGB readout and editable HEX in Qt,
  profile preview/duplicate/delete confirmation, Compatibility
  Center, keyboard shortcuts (Ctrl+Left/Right presets, arrows).
  New tested core module ui_ux (HEX/RGB parsing, presets, apply
  plans, profile preview/duplicate/delete policy, compatibility
  summary, DPI 100-200, shortcuts, duplicate-write skip): 160
  checks, ctest 14/14. Layout preserved, safety unchanged, RAM
  still excluded. No PC test; physical verification pending.

## [0.11.0] - 2026-12-12
- ASUS universal ARGB support: model/series/platform detection
  layer (ROG, ROG Strix, TUF Gaming, Prime, ProArt, WS; Intel and
  AMD), controller-family classification by exact VID/PID, ASUS
  compatibility database (37 families: 1 VERIFIED probe-only,
  21 COMPATIBLE, 4 DETECTED ONLY, 11 UNSUPPORTED) and matrix.
  Command gate unchanged: only the verified AURA 0B05:19AF may
  receive commands; 5V ARGB and 12V RGB kept separate with
  mismatch refusal; effects exposed only for the verified
  controller. Conflict re-check added to every apply (a vendor
  RGB app starting after the last scan pauses control, nothing
  sent, no auto-resume, vendor never terminated). Aura SDK
  licensing audited: no redistribution licence verified, SDK not
  bundled, no runtime dependency. 176 new ASUS checks; full
  suite ctest 13/13. No PC test, no colour command; physical
  verification still pending. Not a 100% ASUS support claim.

## [0.10.0] - 2026-12-12
- Autonomous full-project execution (Phase 4, 2026-12-12): complete
  audit of code, UI, docs, installer, portable package, tests,
  security, performance and accessibility, fixing everything fixable
  without a PC/hardware test. Version bumped 0.9.0 -> 0.10.0 with
  every literal copy consistent (VERSION file, resource files, Inno
  script, About text, render previews, current-version doc lines)
  and new docs/RELEASE-NOTES-v0.10.0.md; the v0.9.0 notes remain as
  history. Defects fixed: NSIS uninstall never deleted
  BACKENDS-AND-SDK.md / HARDWARE-MATRIX.md (leftover docs folder);
  the legacy src/aura_test.py colour script (which also sends
  save-to-board) now refuses to run without an explicit
  owner-present flag and src/README.md labels every legacy script;
  render previews are labelled design renders, not screenshots.
  Accessibility: Win32 keyboard shortcuts (Ctrl+1/2/3 pages, F5
  Check Again read-only, Ctrl+Q normal close path, Esc pickers).
  New tools/audit_release.py (version/installer/data/link checks),
  .gitignore, .gitattributes, SECURITY.md, CONTRIBUTING.md and a
  final hardware acceptance checklist. Builds rebuilt (MinGW
  standalone EXEs, NSIS Setup, portable, project zip) with
  SHA256SUMS.txt; dashboard/compatibility renders regenerated and
  read back. No PC test, no colour command; physical hardware
  acceptance remains PENDING/UNVERIFIED, and the exact blocker list
  is in docs/KNOWN-LIMITATIONS.md.
- Universal modular backends (Phase 3, 2026-12-12): one backend
  registry for ASUS, MSI, Gigabyte, ASRock, Colorful, Biostar, NZXT
  and every existing database family (43 backends: 0 SUPPORTED,
  1 PARTIALLY SUPPORTED — the verified ASUS AURA 0B05:19AF
  controller — 34 DETECTED ONLY, 4 UNSUPPORTED incl. RAM out of
  scope, 2 COMPATIBLE (identification only), 2 UNKNOWN for
  Colorful/Biostar research slots). Identification is not support:
  the command gate requires a verified protocol and the exact
  verified controller, so exactly one backend may send commands and
  its colour output remains hardware-UNVERIFIED. SDK licensing check
  documented in docs/BACKENDS-AND-SDK.md: official SDKs exist for
  some brands, no redistribution licence was verified, no vendor
  DLL is bundled and the bundling gate refuses until one is. 5V
  ARGB (3-pin, addressable) and 12V RGB (4-pin, analog) are separate
  types with voltage-labelled UI and mismatch/unknown refusal.
  Security: DLL search restricted to app dir + System32
  (SetDefaultDllDirectories; comdlg32 loaded from System32 only),
  plugin/DLL/update policy gates (signature + pinned SHA-256,
  HTTPS, user-initiated; unsigned remote code refused), path
  traversal and input validation, in-tree SHA-256. Vendor-conflict
  catalogue widened to every backend brand (23 RGB apps +
  Afterburner/RTSS companions); safe-mode rules unchanged (unknown
  ownership = no write, no auto-resume, vendor apps never
  terminated, motherboard fault = halt, no retry). Backend status
  page model + About-page backend summary (English, RAM never
  shown). 214 new Phase 3 checks; 972 checks total, ctest 12/12
  Debug and Release. Registry overhead measured (build ~0.14 ms
  once, lookup ~0.34 us); Phase 2 performance did not regress.
  No PC test, no colour command; hardware PENDING/UNVERIFIED.
- Low-resource & performance optimization (Phase 2, 2026-12-12):
  measured before/after on the Linux VM simulation (Windows and
  hardware numbers remain UNVERIFIED; no PC test, no colour
  command). One HID enumeration per check pass now serves detection
  and the controller probe (was three), apply reuses the probed
  device path instead of re-enumerating every time, and an
  identical apply (same effect, scaled colour, selection, LED
  counts and header colours) sends no duplicate packet at all in
  the core driver; restore and Check Again always send for real,
  and any failure clears the remembered state so nothing is ever
  falsely assumed. Vendor-process matching uses a precomputed
  catalogue index and the app keeps only catalogue process names
  from the system scan. Device-change bursts coalesce adaptively
  (250 ms settle, 2 s deadline cap) and the fallback polling
  interval backs off while nothing changes; there is still no
  continuous scanning. Logging is async on one bounded-queue
  worker thread with rotation (the UI log no longer opens the
  file per entry or grows without bound); error lines remain a
  sync barrier so evidence is in the file before the caller
  proceeds, and queue-full drops are counted, never hidden.
  Rainbow frame generation, database identification lookup,
  detection matching and JSON parsing lost their per-item
  rescans/allocations. The Win32 UI no longer caches a GDI
  brush/pen per colour forever (stock DC brush/pen, bounded
  wide-pen cache), keeping the partial-repaint behaviour. MinGW
  Release builds garbage-collect unused sections and strip
  symbols, shrinking the standalone EXEs. New optimization test
  suite (46 checks: duplicate suppression, unchanged colour,
  adaptive polling, cancellation, bounded growth); 758 checks
  total, ctest 11/11 Debug and Release. Full measured table:
  docs/BENCHMARK-REPORT.md.
- Verification-defect fixes (2026-12-12): the shipped Win32 app now
  wires real vendor-conflict detection — running processes are
  enumerated (Toolhelp32, names only) and matched against the core
  catalogue (MSI Center/Mystic Light, Armoury Crate/Aura and the
  rest), truthful OwnershipProbeFacts (vendor app/service running,
  HID exclusive-access error, probe complete or not) go through
  evidenceFromFacts / assessOwnershipWithFacts / ConflictManager,
  and Check Again and Reset control send those real facts instead
  of a hardcoded UnknownOwnership, so safe mode can clear on
  verified-free evidence while the device stays deselected until
  explicitly ticked (no auto-resume, vendor apps never terminated,
  merely running is still not a conflict, incomplete probe stays
  unknown with writes off). NRGB-core.exe gained a version resource
  (0.9.0, CompanyName Musa01) and NRGB.exe CompanyName is now
  Musa01 to match Setup (copyright line unchanged). The Inno
  script no longer allows an admin-install override dialog
  (per-user, no admin, always) and the NSIS Finish-page Launch
  tick is now off by default. No PC test and no colour command in
  this pass; hardware verification still pending with the owner.
- Master repair & release pass (2026-12-12): full-project repair
  with pre-repair backup. Core safety: safe mode never writes a
  restore to vendor-owned/unknown-ownership devices, Check Again
  reports real evidence and never auto-resumes (explicit selection
  required), conflict matching cannot be hidden behind companion
  apps, HID partial writes/timeouts/cancellation hardened, Aura
  packet/frame bounds fixed, restore touches selected channels
  only, corrupt-profile backup can no longer be overwritten by
  corrupt content, atomic writes are unique-temp + fsync +
  symlink-refusing, strict JSON/profile/settings parsing, logger
  rotation + recent-entries API, database VID/PID strictness and
  FULLY SUPPORTED capped until hardware verification. UI: working
  profile panel (create/rename/delete/import/export/default),
  Check Again with loading/empty states, error toasts + activity
  log, scrollable device list, Qt N logo/Select-All sync/debounce/
  close-quit fixes. Tests 611 -> 692 checks, ctest 10/10 Release
  and Debug, measured benchmarks in the delivery report. Windows
  x64 standalone EXE cross-built (MinGW, system DLLs only),
  NSIS installer and portable package rebuilt. Physical hardware
  verification still pending with the owner present; no PC test
  and no colour command in this pass.
- Window auto-scale (2026-12-12, after Musa01 found the window
  small on Windows and not like a full app): the window now opens
  large and centred (most of the work area at the design ratio),
  dragging any edge or corner auto-scales the whole UI up or down
  with the aspect ratio locked so it always fills the window with
  no empty margins and is never stretched, the minimum size is
  smaller (880x564 client at 96 DPI) so it can also be made small,
  and moving between displays with different Windows scaling
  (DPI) resizes it to stay the same physical size and sharp.
  Verified by rendering the dashboard large (1600x1025) and small
  (880x564) with no overlap; no PC testing, no colour command.
- Clean-room OpenRGB-method pass (2026-12-12): studied published
  concepts only (zones/resize, direct mode, per-LED frames, profiles,
  save-to-device), no third-party code copied; gap analysis in
  `docs/openrgb-cleanroom-gap-analysis.md`. Added per-header colour
  overrides (each ARGB header its own colour in its EC36 mask slot;
  the firmware effect stays shared per channel type), a per-LED
  direct-frame packet builder, per-mode capability metadata (speed
  is never claimed: no verified speed byte), and a fake-controller
  simulation test suite. Low-resource and UI/UX polish in the same
  pass. No PC testing, no colour command, by the owner's order;
  visual hardware confirmation remains pending with Musa01 present.
- Smoother UI (2026-12-12, after Musa01 tested the EXE and found it
  neither better nor smooth): the design canvas now scales uniformly
  (never stretched) and is supersampled 2x then downscaled, so edges
  and text are anti-aliased; per-monitor DPI awareness; hover states
  on navigation, device rows, toggles, sliders and buttons; animated
  toggle knobs; a dark in-window effect picker instead of the white
  native menu; soft card shadows and a gentle dark-navy gradient;
  gradient N logo; selected-colour preview with hex value; an honest
  empty-state panel when few or no devices are detected (for example
  in Windows Sandbox) instead of a blank card; cached fonts, brushes
  and pens so dragging sliders no longer repaints slowly. English
  only, RAM never shown, dynamic headers, About owner/license kept.
  No PC testing, no colour command, by the owner's order.
- Complete software build (2026-12-12): the shipped Win32 app is now
  wired to the real driver core (it was a static screen before).
  Dynamic header detection, per-header select/deselect, LED count
  setting per header, settings persistence, tray, and honest status.
- AURA protocol corrected clean-room from published protocol facts:
  EC36 only for colour modes, EC3F 0x55 is explicit save-to-board
  (never sent on ordinary apply), EC40 direct apply bit 0x10,
  config table parse fixed (max 120 / configured 60 per header).
- Device identification expanded clean-room: 494 identification
  records and a 387-entry research catalog (133 manufacturers).
  Identification is not support; only the verified ASUS AURA
  0B05:19AF controller may receive commands. RAM stays out.
- No PC testing was done for this build, by the owner's order.
  Visual hardware confirmation remains pending with Musa01 present.
- System tray: a colored state icon (green: running, orange: safe
  mode, red: stopped), a right-click menu (Open / Effects / Exit),
  and double-click to restore the window. Minimizing goes to the tray
  (hidden from the taskbar) and closing with X keeps the app in the
  tray in background mode — only when those options are enabled.
- Startup and tray are optional and **off by default** (Musa01's
  instruction): installing the app turns nothing on by itself, and
  the installer's autostart checkbox is unchecked by default. The
  Settings page has real toggles (Start with Windows / Start
  Minimized / Minimize to Tray / Background Mode) with a clear way to
  turn each one off. When the user enables startup, the app starts
  with Windows and opens minimized in the tray via `--minimized`.
  The HKCU Run registry key is added or removed to match the
  settings.
- Tray tests: 29 checks pass. The real Qt tray test on Windows will
  be done on the PC once power is back.

## [0.9.0] - 2026-12-12
- Stage 4 effects engine (14 effects), Stage 5 conflict protection,
  Stage 6 pages view-model, Stage 7 profiles/restoration,
  Stage 8 resource policy, Stage 9 safety/rollback,
  Stage 10 tests (398 checks in total, ctest 6/6), Stage 12
  docs/installer script.
- Hardware testing, the Qt/Windows build, and the installer build
  will be done on the PC once power is back.


<!-- Stages after Stage 4 (RGB Effects Engine) will be added here. -->

## 0.4.0 — 2026-12-12 (N/RGB minimal UI + MSI safe mode)

- Dashboard following Musa01's photo layout: dark navy, triangle
  logo + N/RGB, sidebar Home/Settings/About, top status bar
  (All Systems OK, Selected Devices x/total, Profile Default),
  Devices card, Lighting Control card (effect dropdown, rainbow
  color bar, Brightness %, Speed %).
- The name is N/RGB everywhere (UI, docs, installer `NRGB-Setup.exe` /
  `NRGB.exe`); the old name was removed from the project and verified
  by grep.
- MSI safe mode in real code: MSI Center merely running is not a
  conflict; on a verified conflict or unknown ownership, writes to
  that device stop, queued writes are cancelled, ownership is
  released, restoration is attempted with its true state reported,
  a SAFE MODE panel is shown (Released + Check Again), the other
  devices keep running, and after recovery the device stays
  deselected — the user selects it again themselves.
- Complete device states: DETECTED, SELECTED, CONTROL ACTIVE,
  DESELECTED, DEFAULT/FIRMWARE CONTROL, CONFLICT DETECTED,
  SAFE MODE, UNSUPPORTED, DISCONNECTED, UNKNOWN OWNERSHIP.
  "RGB ON" is shown only for real CONTROL ACTIVE.
- Tests: blueprint 67/67; 166/166 in total, ctest 4/4 pass.
- Still pending: the real Qt6 UI build and visual comparison with
  the photo, the hardware color test, and the installer build +
  Defender scan — on the PC once power is back. RAM disabled,
  keyboard unsupported, mouse write test pending.

## 0.3.0 — 2026-12-12 (Stage 3: Device Selection System)

- SelectionManager: the desired tick (saved in the profile) and
  active ownership are kept separate, so there is no ambiguous state.
  Select = exclusive ownership + global sync; deselect = commands
  stop, ownership is released, previous/default lighting is restored
  where supported, otherwise a clear warning is shown. Deselecting
  never turns RGB OFF, and a firmware reset/erase never happens.
- Select All / Deselect All, category select/deselect, and
  individual select — every device gets its own result, and one
  device refusing does not stop the others.
- Selection save/restore; an absent device stays pending, with no
  false active state. Hot-plug diff + disconnect recovery.
- Restrictions enforced in code: RAM selection is always disabled
  (it cannot be opened by status/profile, and there are no SMBus
  writes); the mouse (DETECTED ONLY) and keyboard (UNSUPPORTED)
  cannot be selected; an unknown device never receives a command.
- Generic UI names (Motherboard, Mouse, RAM, Keyboard, ARGB Header
  1...); model names only in the database/logs. Exactly as many
  headers as are detected (0/1/4 tested); the fixed 3-header
  fallback was removed.
- Layout-ready UI view-model; ownership conflict bug fixed (only
  that one device becomes read-only).
- Tests: Stage 3, 39/39; Stage 1 (28/28) and Stage 2 (32/32)
  regression pass.

## 0.2.0 — 2026-12-12 (Stage 2: Universal Hardware Support)

- Native Windows HID transport (SetupAPI + hid.dll, overlapped IO
  timeout, no polling, no third-party runtime). On non-Windows, a
  null transport; detection honestly reports "could not be
  determined".
- ASUS AURA C++ driver (`0B05:19AF`): onboard RGB and ARGB headers as
  separate channels, each header individually selectable/deselectable,
  packets sent only to the selected channel. 15 hardware effects, all
  `tested=false` / "testing pending". The probe reads the firmware
  and config table (read-only). Header occupancy is not detected —
  the UI says so plainly. Restore = AURA default rainbow.
- Mouse driver (Glorious Model O `258A:0036`): configuration read +
  parse verified; writing is not implemented at all
  (`kWriteEnabled=false`, EEPROM caution). Status: DETECTED ONLY.
- Keyboard (Bloody MS68 `1956:BA11`) remains UNSUPPORTED; capture
  plan in `docs/keyboard-ms68-capture-plan.md`.
- RAM (G.Skill Trident Z5 Neo) DETECTED ONLY; detection never probes
  an SMBus record, and there are no SMBus writes, no PawnIO, and no
  admin service.
- Device database: only 4 verified records. Research catalog:
  19 manufacturer ecosystems, all UNKNOWN HARDWARE.
- Tests: Stage 2, 31/31 (later 32/32 with the header-count test);
  Stage 1 regression 28/28.
- Still pending: MSVC compile verification of the Windows HID
  transport and the hardware color test — on the PC once power is
  back.

## 0.1.0 — 2026-12-12 (Stage 1: Software Foundation)

- `PROJECT-SPEC.md` (Musa01's specification preserved) and
  `STAGE-1-PLAN.md` (architecture, OpenRGB license/suitability
  review).
- C++20 core library (Qt-free): types/statuses + the
  command-permission rule, dependency-free JSON, a structured local
  logger (no telemetry), profile/config managers (atomic write, .bak
  backup, corrupt-file recovery), a device database (invented
  statuses rejected), an ownership/conflict manager (there is no
  code path that terminates a vendor app), an isolated driver
  interface (ownership gate, exception isolation, bounded retries),
  and effects catalogue validation.
- CMake: core + foundation + tests; the UI target is built if Qt6 is
  found, otherwise skipped with a clear message.
- The device database's 4 verified records; no fake compatibility
  claims. No OpenRGB code is included (GPL-2.0; no copying or linking
  without a license decision).
- Tests: 28/28 pass (g++ 13.3, C++20, no warnings).

## 0.9.1 — 2026-12-12 (review fixes)
- Fixed a device-isolation regression: motherboard write failures
  classified as vendor/exclusive-access conflicts or ownership doubt
  no longer trigger the global motherboard safety halt. The affected
  device enters safe mode; unrelated devices remain available.
- Added a regression test for motherboard exclusive-access conflict
  isolation and continued GPU control.
- Removed an unused dashboard-model parameter; build warning cleared.
- Independent verification: GNU C++ 14.2, C++20, build successful,
  ctest 9/9 passed. Qt6 UI and physical MSI hardware validation remain
  outstanding; no hardware compatibility claim is made.

## Unreleased — master repair, Part A: build system, installers, docs (2026-12-12)

- Build system: the root `VERSION` file is now the single source of
  truth for the version (CMake and the NSIS installer read it; the
  Inno Setup `MyAppVersion`, `cpp/app/nrgb.rc` and the About text
  remain literal copies to keep in sync). Win32 output goes to
  `win32/<Config>/` and the optional Qt UI to `qt/<Config>/`, so
  the two `NRGB.exe` files and Debug/Release builds can never
  overwrite each other. Warnings (`/W4 /permissive-` or
  `-Wall -Wextra -Wpedantic`) apply to every target, with
  `NRGB_WARNINGS_AS_ERRORS`, `NRGB_BUILD_TESTS` and
  `NRGB_ENABLE_QT_UI` options. On Windows the console core check
  ships as `NRGB-core.exe` beside the app.
- Fixed a real build bug: CTest ran `urgb_stage456_tests` from the
  build directory while it loads `data/device-database.json` by
  relative path, so a clean build failed 17 checks (138 pass /
  17 fail, ctest 9/10) although the same binary passed 155/155
  from the source directory. All tests now run with the source
  tree as working directory.
- `build_windows_release.bat` now builds the standalone Win32 app
  by default (Qt is optional, `build_windows_release.bat Release
  qt`, staged separately in `dist\windows-qt\`), supports
  Debug/Release and MSVC or MinGW-w64, runs CTest, and stages
  `dist\windows\` (installer source) plus `dist\portable\NRGB\`.
  `BUILD-WINDOWS.txt` no longer claims a Windows EXE cannot be
  built on Linux: the MinGW-w64 cross-build produces the genuine
  standalone EXE, with exact commands for both routes.
- Installers: both scripts are at 0.9.0, English only, and package
  the same staged `dist\windows\` files (the Inno script previously
  said 0.4.0, contained Roman Urdu, and referenced a non-existent
  `build\deploy\` Qt output). License page before any choices;
  desktop shortcut and "Start with Windows" optional and off by
  default, with the startup entry matching the app's own Settings
  toggle (`N/RGB` Run value, quoted path, `--minimized`). Both
  install per-user to `%LOCALAPPDATA%\Programs\NRGB` with no admin
  rights (settings live beside the EXE; the NSIS script previously
  installed to Program Files as admin). Neither closes, disables
  or uninstalls any vendor app, and neither installs a driver,
  RAM/SMBus backend or service. Uninstall removes only installed
  files/shortcuts/startup entry and keeps user settings, profiles
  and logs. Outputs: `dist\NRGB-Setup.exe` (NSIS) and
  `dist\NRGB-Setup-Inno.exe` (Inno) — ship one, Defender-scan it.
- Docs (`README.md`, `docs/USER-MANUAL.md`,
  `docs/KNOWN-LIMITATIONS.md`, `docs/HARDWARE-MATRIX.md`,
  `docs/RELEASE-NOTES-v0.9.0.md`, `docs/DEVELOPER.md`,
  `installer/README.md`, `portable/README.txt`) now state the
  actual position consistently: implemented vs software-tested vs
  hardware-verified kept separate; colour sending to the verified
  AURA controller is implemented and simulation-tested (the old
  "sending colours is still disabled" text was stale), but visual
  hardware confirmation is still pending and no PC hardware test
  has been done for this build. RAM UI/control stays out (a
  database identification record may remain; never shown, probed
  or controlled). AURA mode count, Qt-as-optional, per-user
  install and portable contents corrected throughout.
