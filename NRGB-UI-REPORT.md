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
