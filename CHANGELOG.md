# N/RGB — Changelog

Every version states the truth: what has been verified, and what is
still pending. Mock/unit tests are not proof of hardware
compatibility.

<!-- Space for the parent: add Stage 4+ entries here, at the top, with
     the new version number. The entries below cover Stages 1-3 plus
     the N/RGB UI (2026-12-12). -->

## [Unreleased]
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
