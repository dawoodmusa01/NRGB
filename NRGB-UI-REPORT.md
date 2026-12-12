# N/RGB — Minimal UI Blueprint + MSI Safe Mode Report (2026-12-12)

The layout (photo) and blueprint Musa01 sent have been transferred in
full. The app's name is **N/RGB** everywhere — UI title, sidebar,
installer (`NRGB-Setup.exe` / `NRGB.exe`; a slash cannot be used in a
file name), and docs. The old name no longer exists anywhere in the
project (verified by grep). The plan was written first:
`NRGB-UI-PLAN.md`. The existing architecture and unrelated files are
preserved; the Noor SOUL/MEMORY/IDENTITY files were not touched.

## 1. Benefits / gains
- The photo layout exactly as shown: dark navy, triangle logo +
  N/RGB, sidebar Home (purple selected)/Settings/About, Running green
  dot, top bar (green tick All Systems OK, Selected Devices x/total,
  Profile Default), left Devices card (icon, generic name, short
  detail, purple toggle, state), right Lighting Control (effect
  dropdown, rainbow color bar, Brightness %, Speed %).
- Truthfulness preserved: RGB ON only for real CONTROL ACTIVE; RAM
  disabled with testing pending, Keyboard UNSUPPORTED, Mouse write
  test pending; exactly as many headers as are detected; specific
  model names never appear in the UI; only actually detected devices,
  no invented names.
- MSI safe mode is in real code: MSI Center merely running is not a
  conflict; on a verified conflict or unknown ownership, writes to
  that device stop, queued writes are cancelled, ownership is
  released, restoration is attempted with its true state reported, a
  SAFE MODE panel is shown (N/RGB control: Released, Check Again),
  the other devices keep running, and after recovery the device stays
  deselected until the user selects it again themselves.
- All of the blueprint's device states: DETECTED, SELECTED,
  CONTROL ACTIVE, DESELECTED, DEFAULT/FIRMWARE CONTROL,
  CONFLICT DETECTED, SAFE MODE, UNSUPPORTED, DISCONNECTED,
  UNKNOWN OWNERSHIP.
- On deselect, pending writes are cancelled and lighting is restored
  where supported; deselecting never turns RGB OFF. On shutdown,
  queued writes are cancelled.

## 2. Losses / risks
- Qt6 is not on this machine and the power is out, so the PC is off:
  the real Qt UI build and the visual comparison with the photo will
  happen on the PC once power is back. The UI code is written and the
  dashboard model is tested, but it has not been seen on screen — no
  such claim is being made.
- A real MSI conflict has not been tested on hardware (Musa01's PC
  has no MSI board; the motherboard is ASUS). The safe mode logic is
  verified by mock tests, which are not proof of hardware
  compatibility.
- The real ownership check behind "Check Again" will be verified on
  the PC; until then the UI reports unknown ownership and safe mode
  stays in force — no false "it is free" claim.
- RAM testing/selection is still disabled until Musa01 says
  otherwise; the keyboard is unsupported; the mouse write test is
  pending. There is no resource benchmark yet (Stage 10), and no
  idle RAM/CPU claim has been made.

## 3. What changed / planned
Files changed:
- `NRGB-UI-PLAN.md` (new, implementation plan)
- `cpp/include/urgb/device_state.hpp` (new: states, restoration,
  ownership evidence, safe mode info)
- `cpp/include/urgb/selection.hpp`, `cpp/src/selection.cpp`
  (safe mode, assessOwnership, checkAgain, deviceState, applyEffect,
  queued-write cancel on deselect/conflict, restoration tracking)
- `cpp/include/urgb/driver.hpp`, `cpp/src/driver.cpp`
  (write queue, per-device cancel, shutdown)
- `cpp/include/urgb/ui_model.hpp`, `cpp/src/ui_model.cpp`
  (N/RGB dashboard view-model: sidebar, top bar, device rows, header
  count, safe-mode panel, lighting panel)
- `cpp/app/ui_main.cpp` (complete Qt UI following the photo layout,
  N/RGB)
- `cpp/tests/test_nrgb.cpp` (new, blueprint tests)
- `CMakeLists.txt` (project NRGB 0.4.0, nrgb_ui target with output
  NRGB, nrgb_tests)
- `README.md`, `src/noor_argb.py`, `src/devices.py`, `src/hidwin.py`
  (N/RGB name / NRGB installer)
- `docs/nrgb-ui-safe-mode.md` (new), and this report

Tests (actual runs, on this machine):
- Clean build, no warnings (g++ C++20 -Wall -Wextra).
- Stage 1: 28/28, Stage 2: 32/32, Stage 3: 39/39 (no regression;
  one warning's wording was restored to the original so the old test
  keeps passing).
- N/RGB blueprint: 67/67 — MSI installed/running without control is
  not a conflict, Mystic actively controlling, exclusive-access
  conflict, unknown ownership, one device in conflict while the rest
  stay active, deselect restoration confirmed/unconfirmed,
  disconnect/reconnect (safe mode does not recover by itself),
  shutdown during operation, repeated conflict/recovery cycles,
  dashboard layout/name/header counts 0-1-4/RGB ON truthfulness/
  safe-mode panel fields, and the RAM/keyboard/mouse restrictions.
- 166/166 in total, ctest 4/4 pass. Python prototype compile check
  passes.
- Mocks are used in unit tests only; no hardware compatibility claim.

Hardware verification status: not done — the power is out and the PC
is off. Once power is back: build the Qt UI on the PC, compare it
visually with the photo, test AURA colors/effects and the header
count on real hardware, build the installer and run a Defender scan,
and verify the real Check Again ownership check.

Planned next: on Musa01's approval, Stage 4 (RGB Effects Engine) as
specified, or the hardware test first once power is back — whichever
Musa01 says.

## Verification addendum — 2026-12-12 (uploaded ZIP review)

The uploaded archive was rebuilt independently after review. Two issues
were corrected:

- Removed the unused `headersDetected` parameter from the dashboard
  subtitle helper; the previous clean-build/no-warning statement was
  not accurate for the uploaded snapshot.
- Corrected a safety-policy bug: a write-time `Conflict` or
  `OwnershipDoubt` on the motherboard was being passed to the global
  motherboard halt path. These ownership failures are now device-scoped
  and isolate only the affected device; unrelated devices remain
  available. Other motherboard safety faults retain the global halt.
- Added a regression test that simulates an exclusive-access conflict
  on the motherboard, verifies that it enters device-only safe mode,
  and verifies that the GPU remains controllable.

Validation on this review environment: GNU C++ 14.2, C++20;
`cmake --build build -j2` succeeded and `ctest --test-dir build
--output-on-failure` passed 9/9 suites. The Qt6 UI target was skipped
because Qt6 is not installed here. No real MSI/Mystic Light hardware
was available. Runtime safe mode reacts to an actual backend
exclusive-access/conflict/ownership error; proactive MSI process
presence alone is deliberately not treated as proof of device
ownership. Hardware verification remains outstanding.

## UI/UX redesign addendum — 2026-12-12

The Qt dashboard presentation has been refined while keeping the approved
minimal Home / Settings / About navigation and the existing device-control
logic:

- Rebalanced dark navy surfaces, clearer text hierarchy, softer borders,
  consistent rounded corners, and restrained violet accents.
- Added a clear Control Center heading and short purpose line; the running
  state is now a compact status pill rather than a loose text label.
- Tightened sidebar navigation spacing and selected/hover states.
- Standardized card padding and spacing, improved status/count typography,
  and clarified that lighting changes apply only to selected devices.
- Increased the default window size to 1280×800 with a 980×640 minimum to
  reduce cramped controls on smaller desktop layouts.

This is a source-level UI redesign. The Qt6 target was not compiled or
rendered in this Linux environment because Qt6 Widgets is unavailable;
therefore pixel-level visual QA, Windows DPI scaling, and live interaction
testing remain pending on a Windows Qt6 build. The core C++ build and all
9 existing test suites pass; these tests do not validate the Qt rendering.

## v0.11.0 UI merge — stage-1 stronger UI + UI/UX master (2026-12-12)

Version stays **0.11.0**. Only UI files changed:
`cpp/app/win32_main.cpp`, `cpp/app/ui_main.cpp`,
`tools/render_layout.py`, and this report. Core, CMake and
`VERSION` were not touched; safety logic, vendor handling and the
no-RAM-on-screen rule are unchanged. App text stays English; the
N logo is unchanged.

Merged from the stage-1 stronger UI (which was based on v0.10):
- Top pill now reads **"App Running"** (App Paused / App Stopped
  when effects are paused or control is stopped), with matching
  pill colours, in Win32, Qt and the renders. The sidebar state
  uses the same wording.
- **"Selected channels / devices"** replaces "Selected devices"
  in the status card; the lighting card now says "Applies to
  selected channels / devices only" and the Win32 preview box /
  render chips state exactly how many selected channels/devices a
  change applies to.
- **"LED count (manual)"** is named in the Devices subtitle
  ("LED count (manual) per ARGB header") and in the stepper
  tooltip/accessible name (Qt spin box, Win32 hover tooltip).
- **Tooltips**: Win32 gained painted hover tooltips (scaled with
  the design canvas) for nav, App Running pill, profile box,
  Check again, Select all, device toggles, LED steppers, effect
  box, colour bar, preset swatches, white swatch and sliders.
  Qt gained matching `setToolTip` text plus accessible names and
  a visible focus ring.

UI/UX master additions, layout preserved:
- **Colour preset swatches** (Red, Orange, Yellow, Green, Cyan,
  Blue, Purple, Pink + White): one click sets the colour through
  the same safety-gated apply path; the current preset is ringed.
- **HEX/RGB**: Win32 shows the live HEX beside the presets and
  HEX + RGB in the selected-colour preview. Qt has an editable
  HEX field (`#RRGGBB`, Enter to apply, invalid values rejected
  with a status message and nothing sent) plus a live
  "RGB r, g, b" readout; an exact HEX/profile colour is kept as
  the sent colour until the rainbow bar or a preset is used.
- **Profiles**: saved-profile **preview** line (effect, HEX,
  brightness, speed, saved selected channel/device count, read
  from the profile file, not the unsaved look), **Duplicate**
  action (name prompt, core `ProfileStore::duplicate`), and a
  clearer **delete confirmation** (Win32 two-step "Confirm
  delete" with cannot-be-undone wording; Qt Yes/No dialog with
  No as the default). Existing Save/New/Rename/Import/Export/
  Set-as-default behaviour is unchanged.
- **Compatibility Center**: labelled section on the About page
  (Win32 + Qt) with live backend counts from the registry and
  the honest status lines (identification is not support, 5V/12V
  never interchanged, no vendor SDK DLL bundled). The render's
  compatibility page title is now "Compatibility Center".
- **DPI/responsive scaling**: unchanged mechanisms preserved —
  Win32 uniform design-canvas scaling + per-monitor DPI, Qt
  stylesheet scaling on resize. New elements use the same
  geometry/layout systems, so they scale with the window.
- **Keyboard accessibility**: existing shortcuts kept —
  Ctrl+1/2/3 switch page, F5 Check again, Ctrl+Q quit (Qt now
  has these too, via QShortcut, through the normal close/tray
  rules). **New shortcuts**: Ctrl+Left / Ctrl+Right cycle the
  colour preset swatches (both UIs; inert while typing a profile
  name in Win32, and while the Qt HEX field has focus so word
  navigation still works); Win32 plain arrow keys adjust
  brightness (Up/Down) and speed (Left/Right) by 5 through the
  same debounced apply as slider drags. Qt sliders/toggles keep
  native Tab/arrow behaviour; swatches, HEX field and toggles
  are focusable with accessible names.

Verification (this machine, 2026-12-12):
- `python3 tools/render_layout.py` ran clean and regenerated all
  renders in `~/workspace/your_files/nrgb-layout/`
  (01-home-dashboard 1600x1025, small 880x564, 02-07 1280x820).
  The dashboard, profiles and compatibility renders were read
  back and checked visually: App Running pill, Selected channels
  / devices, LED count (manual) subtitle, preset swatches,
  HEX/RGB readout and applies-to chips all fit with no overlap.
  Renders are design previews, not screenshots of the running app.
- Win32 cross-compile check passed:
  `x86_64-w64-mingw32-g++ -std=c++20 -Wall -Wextra -Icpp/include
  -c cpp/app/win32_main.cpp` (object only; EXE link/GitHub are
  the parent task). No warnings.
- Qt6 is not installed on this machine, so `ui_main.cpp` could
  not be compiled here; it was checked by careful review/grep
  (includes, captures, profile-button indices, shortcut wiring).
  A Windows Qt6 build still needs to confirm it visually.
- Hardware behaviour is unchanged and still not visually
  verified; no new hardware claim is made.
