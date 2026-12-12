# Stage 3 Report — Device Selection System (2026-12-12)

Stage 3 started on Musa01's approval. Per the workflow, Stage 3 is to be
completed and then work stops here; Stage 4 will not start without
approval. Power is out and the PC is off, so hardware testing has not
happened yet — what remains is written clearly below, with no false
completion claim.

## What was built
- **SelectionManager** (`cpp/include/urgb/selection.hpp`,
  `cpp/src/selection.cpp`): a clear ON/OFF state for every device —
  the desired tick (saved in the profile) and active ownership are
  separate, with no ambiguous state.
  - Select: exclusive ownership, configuration available, included in
    global sync, selection saved in the profile.
  - Deselect: commands stop first, ownership is released, then the
    previous/firmware-default lighting is restored where supported. If
    restore is not supported or fails, a clear warning is shown; lighting
    is not turned off without reason, the device is never reset and its
    firmware never erased, unrelated settings are not touched, and there
    is no interference with manufacturer software.
  - Select All / Deselect All, category select/deselect, individual
    select — each device's result is reported separately: changed,
    refused with the reason, warnings. If one is refused, the rest do
    not stop.
  - Selection save and last-selection restore: a device that is not
    plugged in stays pending, its tick is remembered, and there is no
    false active state.
  - Automatic detection + hot-plug: every scan produces a diff
    (appeared/disappeared). On disconnect, commands stop and ownership is
    released, with the tick remembered; when reconnected, ownership
    recovers automatically (if there is no conflict) — disconnect recovery.
  - On vendor conflict, only that device goes read-only; the rest keep
    running. There is no path in the code at all to
    terminate/disable/uninstall any vendor app, including MSI Center.
- **Restrictions in the code, not only in the UI:**
  - RAM selection is always disabled until Musa01 himself says otherwise.
    This gate is on category/connection; it does not open even if the
    status changes. RAM cannot be selected from a profile either. No
    SMBus write.
  - The mouse, DETECTED ONLY (write test pending), cannot be selected,
    and the reason "write test is pending" is given clearly.
  - The keyboard, UNSUPPORTED, cannot be selected, and no command is
    ever sent to it.
  - Unknown hardware can never be selected or sent a command.
- **Generic UI names (Musa01's instruction):** the UI shows only
  Motherboard, Mouse, RAM, Keyboard, ARGB Header 1... Specific model
  names never appear in the UI; they exist only inside the database/logs.
- **Headers based on the detected count:** as many ARGB headers appear in
  the UI as are actually detected — 1 detected means 1, 4 detected means 4.
  If none are detected, not even one header appears, only the clear line
  "ARGB headers could not be detected". The old fixed 3-header fallback
  has been removed; no command is sent to an undetected header either.
- **Layout-ready UI model** (`ui_model.hpp/.cpp`): the view-model with
  cards/zones/state/reason is separate from the layout. When Musa01's
  layout arrives, only the presentation will change; the selection/
  hardware logic will not be touched.
- Fixed a bug in the ownership manager: when a conflict occurred, the
  wrong device could be deselected; now only that device goes read-only.
- Docs: `docs/stage3-selection.md`. Version 0.3.0.

## Tests (on this machine, actual run)
- CMake configure + build: pass (g++ 13.3, C++20, -Wall -Wextra, no
  warnings).
- Stage 1 unit tests: **28/28 pass** (no regression).
- Stage 2 unit tests: **32/32 pass** (one new test: no header is shown
  before the probe).
- Stage 3 unit tests: **39/39 pass** — individual select/deselect,
  global sync, deselect restore, restore unsupported/failure warning,
  RAM/mouse/keyboard/unknown refused, RAM gate does not open via status,
  Select All/Deselect All, category select/deselect, selection
  save/restore, RAM/keyboard/unknown refused from a profile, absent
  device pending, hot-plug recovery, disconnect release, vendor conflict
  device-level, only the Motherboard selectable among the actual database
  records, generic UI names, headers at detected counts of 0/1/4.
- The mock driver exists only in unit tests; it is not evidence of
  hardware compatibility.

## What remains (the truth, not a claim)
- Power is out and the PC is off: actual hardware testing has not
  happened. The actual colour/restore visual confirmation for select/
  deselect, header count probe, hot-plug on actual USB, installer, and
  Defender scan will happen on the PC after power returns.
- The Qt6 UI build will happen on the PC; when Musa01's layout arrives,
  the UI will be transferred onto it (the view-model is ready).
- The mouse write test is pending, so mouse selection is disabled.
- Keyboard protocol capture is pending; the keyboard is unsupported.
- RAM only when Musa01 himself says so; until then selection is disabled
  and there is no test.
- Resource targets are not claimed yet; benchmarking is in Stage 10.

## Next stage (on approval)
Stage 4 — RGB Effects Engine: static, rainbow, breathing, wave, color
cycle, gradient, flash, strobe, pulse, meteor, reactive, temperature,
music sync, custom — each effect only with the device's supported
settings, per-device and synchronized, hardware-side animation preferred.

**Stage 3 stops here. Stage 4 approval is required.**
