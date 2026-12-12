# N/RGB — Minimal UI Blueprint + MSI Mystic Light Safe Mode: Implementation Plan

Date: 2026-12-12. The layout Musa01 sent is the approved layout; the
interface will not be redesigned and no unnecessary dashboard elements
will be added. The app's name is **N/RGB** (Musa01's instruction; the
old name will not be used anywhere).

## Existing project inspection (before starting)
- C++20 core `urgb_core`: types, device database, detection,
  ownership, driver manager (crash isolation, bounded retries),
  effects validation, AURA driver (onboard + ARGB header channels,
  detected count), peripheral drivers (mouse read-only, keyboard
  unsupported), selection manager (Stage 3: desired/active,
  select/deselect, restore warning, hot-plug, device-level vendor
  conflict), layout-ready `ui_model` (generic names, headers by
  detected count), atomic JSON config/profiles.
- The Qt6 UI is still a placeholder (`cpp/app/ui_main.cpp`); Qt is not
  on this machine, so the UI build will happen on Musa01's Windows PC
  (the power is out and the PC is off).
- Tests: Stage 1 28/28, Stage 2 32/32, Stage 3 39/39 were passing.
- Restrictions remain in force: RAM testing/selection disabled until
  Musa01 says otherwise, keyboard unsupported, mouse write test
  pending, an unknown device never receives a command, there is no
  code path that closes/disables/uninstalls any vendor app including
  MSI Center, and the Noor SOUL/MEMORY/IDENTITY files are not touched.

## Plan
1. **Device states** (`device_state.hpp`): DETECTED, SELECTED,
   CONTROL ACTIVE, DESELECTED, DEFAULT/FIRMWARE CONTROL,
   CONFLICT DETECTED, SAFE MODE, UNSUPPORTED, DISCONNECTED,
   UNKNOWN OWNERSHIP. CONTROL ACTIVE only when a real write has
   succeeded and control is established; on tick/ownership alone, the
   state is SELECTED.
2. **Ownership evidence + MSI safe mode** (selection manager):
   evidence types — VerifiedFree, VerifiedVendorOwned,
   ExclusiveAccessConflict, UnknownOwnership, VendorAppRunningOnly.
   MSI Center merely running is NOT a conflict. On a real conflict or
   unknown ownership: writes to that device stop immediately, queued
   writes are cancelled, ownership is released, restoration is
   attempted (reported truthfully as Confirmed / Unconfirmed /
   Unsupported), the device enters SAFE MODE, its controls are
   disabled, the other devices keep running, and a diagnostic log
   entry is written. When the conflict clears, ownership is NOT
   taken back automatically; even after "Check Again" the device
   stays deselected and the user selects it again themselves.
3. **Write queue** (driver manager): queued applies, per-device
   cancel, and on shutdown everything is cancelled and new writes are
   refused (safe shutdown).
4. **N/RGB dashboard view-model** (`ui_model` extension): sidebar
   Home/Settings/About, top bar (System Status, Selected x/total,
   Active Profile), left Devices panel (generic name + category,
   toggle, Select All/Deselect All, status indicator, only actually
   detected devices, headers by detected count), right Lighting
   Control panel (Effect dropdown, Color picker, Brightness, Speed).
   Safe-mode panel fields: "SAFE MODE — MSI CONFLICT", "N/RGB
   control: Released", "Hardware status: Ownership conflict", "RGB
   restoration: Confirmed/Unconfirmed/Unsupported", "Action: Check
   Again". No charts, analytics, decorative cards, news, or cloud.
5. **Qt UI** (`ui_main.cpp`): the blueprint layout exactly as
   specified, wired to the dashboard view-model, with detection from
   the real transport (if nothing is found, an empty list and a clear
   status; an invented device, never). The build happens on the PC.
6. **Name**: UI title, docs, and installer name are N/RGB everywhere.
   Internal target/file names cannot contain a slash, so `nrgb` is
   used there; the display name is always N/RGB.
7. **Tests** (`test_nrgb.cpp` — the file name is internal, the display
   name is N/RGB): MSI installed but not running, running without
   Mystic control, Mystic actively controlling, exclusive-access
   conflict, unknown ownership, one device in conflict while the rest
   stay active, deselect restoration (confirmed/unconfirmed/
   unsupported), disconnect/reconnect, shutdown during operation
   (queued writes cancelled), repeated conflict/recovery, the
   dashboard model (generic names, header count, selected/total,
   safe-mode panel fields), and RAM/keyboard/mouse restriction
   regression. Mocks are for unit tests only; no hardware
   compatibility claim.
8. **Report**: benefits/gains, losses/risks, what changed/planned,
   files changed, tests/results, hardware verification status, and
   known limitations. No completion claim based on mocks.
