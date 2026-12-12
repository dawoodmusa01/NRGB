# N/RGB — Developer Documentation

Version 0.9.0 · 2026-12-12 · C++20 + Qt 6 Widgets · Windows 10/11

Owner: Musa01.

Read `PROJECT-SPEC.md` first — it is the binding specification
(stages, conflict rules, resource targets, Musa01's restrictions).
Stage reports (`STAGE-1/2/3-REPORT.md`, `NRGB-UI-REPORT.md`) record
what is actually done and verified; this file describes how to build
and extend the code without breaking its safety rules.

## Architecture

Two parts, strictly separated:

- **Core library** (`cpp/`, target `urgb_core`) — pure C++20, no Qt
  dependency, builds and unit-tests on any machine (developed/tested
  with g++ 13.3 on Linux; MSVC on the Windows PC).
- **Qt UI** (`cpp/app/ui_main.cpp`, target `nrgb_ui`, output `NRGB.exe`)
  — built only where Qt 6 is found. CMake skips it with a clear
  message otherwise; the core and tests never depend on Qt.

A Python prototype (`src/noor_argb.py`, `src/devices.py`,
`src/hidwin.py`) predates the C++ app and holds verified protocol
knowledge (AURA probe, mouse config read). It is reference material,
not the shipping app.

### Layers (core)

| Layer | Files | Job |
|---|---|---|
| Types / statuses | `urgb/types.hpp` | Compatibility statuses, device record schema, command-permission rule (unknown/unsupported never get commands) |
| JSON | `urgb/json.hpp/.cpp` | Dependency-free JSON parse/serialize; malformed input rejected |
| Logging | `urgb/logger.hpp/.cpp` | Structured local log; no telemetry, ever |
| Config / profiles | `urgb/config.hpp/.cpp` | Profile + config managers; atomic write (temp + rename), `.bak` backup, corrupt-file recovery to previous valid copy, validation |
| Device database | `urgb/device_database.hpp/.cpp`, `data/device-database.json` | Verified records only; VID/PID lookup; invented statuses rejected |
| Research catalog | `data/research-catalog.json` | 19 manufacturer ecosystems, all `UNKNOWN HARDWARE` — research notes, **not** support claims |
| Detection | `urgb/detection.hpp/.cpp` | HID enumerate, VID/PID match; unknown HID = `UNKNOWN HARDWARE`; SMBus records are never probed |
| HID transport | `urgb/hid_transport.hpp`, `cpp/src/hid_transport_win.cpp` | Windows SetupAPI + hid.dll; enumerate/open/read/write/feature reports, overlapped IO with timeout; no polling. Non-Windows builds get a null transport and detection honestly reports "could not detect" |
| Drivers | `urgb/driver.hpp/.cpp`, `urgb/aura_driver.hpp/.cpp`, `urgb/peripheral_drivers.hpp/.cpp` | Isolated per-device backends; ownership gate checked before every write; exception isolation (one driver failing never crashes the app); bounded retries with backoff; per-device write queue with cancel (deselect/conflict/shutdown) |
| Ownership / conflict | `urgb/ownership.hpp/.cpp`, `urgb/device_state.hpp` | One device, one owner; vendor conflict makes only that device read-only; device states (DETECTED, SELECTED, CONTROL ACTIVE, DESELECTED, DEFAULT/FIRMWARE CONTROL, CONFLICT DETECTED, SAFE MODE, UNSUPPORTED, DISCONNECTED, UNKNOWN OWNERSHIP); restoration state tracked honestly |
| Selection | `urgb/selection.hpp/.cpp` | Desired tick (saved in profile) vs active ownership, kept separate; select/deselect, Select All / Deselect All, category select, hot-plug diff, disconnect recovery, MSI safe mode (`assessOwnership`, `checkAgain`) |
| Effects | `urgb/effects.hpp/.cpp` | Effect catalogue; per-device verified-effect validation; brightness/speed clamp; HEX color parse |
| UI model | `urgb/ui_model.hpp/.cpp` | Layout-independent dashboard view-model (sidebar, top bar, device rows, header count, safe-mode panel, lighting panel). Presentation changes never touch selection/hardware logic |

UI names are generic by Musa01's instruction: Motherboard, Mouse,
Keyboard, ARGB Header 1... Only detected devices are shown; RAM is
out of scope and is not shown at all. Exact model names live only
in the database/logs, never on screen. The app, installer and
shortcuts use the N logo (`assets/nrgb.ico`, `assets/nrgb-logo.png`).

## Build (Windows PC)

Prerequisites: Visual Studio 2022 (MSVC, C++ workload), CMake ≥ 3.20,
Qt 6 (Widgets, MSVC build). No other third-party runtime; the app is
fully offline (no account, telemetry, ads, cloud).

```bat
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 ^
      -DCMAKE_PREFIX_PATH=C:\Qt\6.x.x\msvc2022_64
cmake --build build --config Release
```

Targets: `urgb_core` (library), `urgb_foundation` (console check that
prints the honest state of the 4 database records), `nrgb_ui`
(`NRGB.exe`, only when Qt6 is found), plus nine test executables.

Deploy Qt DLLs next to the exe before packaging/portable use:

```bat
mkdir build\deploy
copy build\Release\NRGB.exe build\deploy\
windeployqt --release build\deploy\NRGB.exe
```

Status honesty: v0.9.0 is the first test build; hardware lighting
control has not been verified on real hardware yet and sending
colours to hardware is still disabled in that build (see
`docs/RELEASE-NOTES-v0.9.0.md`). Core + tests were independently rebuilt on Linux (GNU C++ 14.2, C++20, `-Wall -Wextra`) with no compiler warnings after the review fix. Still to verify on
the Windows PC: MSVC compile of `hid_transport_win.cpp`, Qt UI
build, visual match against Musa01's layout photo, AURA
colour/effect + header-count hardware test, and a Defender scan of
the installer.

## Tests

```bat
ctest --test-dir build -C Release --output-on-failure
```

(or run the test executables directly; stage 2/3 tests take
`data/device-database.json` as an argument.)

Latest independent review (2026-12-12): ctest 9/9 passed with GNU C++ 14.2; see `NRGB-UI-REPORT.md` verification addendum for the exact review changes and limitations. Earlier stage-specific check counts below describe their original runs, not the aggregate current CTest count.

- `urgb_tests` — Stage 1 foundation: 28/28 (JSON, profile
  save/load/backup/corruption recovery, ownership gate, driver
  isolation, database validation).
- `urgb_stage2_tests` — hardware layer: 32/32 (AURA packet shape,
  firmware/config parse, only-selected-header writes, mouse
  read/write-refuse, keyboard refuse, RAM never probed, research
  catalog all UNKNOWN).
- `urgb_stage3_tests` — selection: 39/39 (individual/category/all
  select, deselect restore + warnings, RAM/mouse/keyboard/unknown
  refusals, RAM gate not opened by status change or profile,
  hot-plug recovery, header counts 0/1/4, generic UI names).
- `nrgb_tests` — UI blueprint + MSI safe mode: 67/67 (conflict
  variants, deselect restoration confirmed/unconfirmed,
  disconnect/reconnect without auto-recovery, dashboard honesty).

Rules: mock drivers/transports exist **only** in unit tests and are
never evidence of hardware compatibility. Tests are never weakened,
removed, or skipped to make a stage pass; a failed test is documented
in the stage report.

## Adding a new driver

1. **Research first.** Documented protocol or capture plan (see
   `docs/keyboard-ms68-capture-plan.md` for the pattern). No blind
   commands to unknown hardware, ever.
2. **Database record.** Add the exact model/revision/category/
   connection/VID-PID/effects/LED count/zones/brightness/speed/
   save-restore capability/firmware limitations/known issues/driver
   version/status to `data/device-database.json`. Status starts at
   `DETECTED ONLY` (or `UNSUPPORTED`) and only rises after real
   hardware communication **and** functionality are verified with
   Musa01. Brand support is not model support; the research catalog
   stays `UNKNOWN HARDWARE` until a specific model is verified.
3. **Driver class.** Implement the driver interface
   (`urgb/driver.hpp`) as an isolated backend: every write passes the
   ownership gate; exceptions are contained; retries are bounded
   with backoff; deselect/conflict/shutdown cancels queued writes.
   Effects are declared per-device with `tested=false` until visually
   confirmed on hardware ("test pending" in the UI).
4. **Selection gates.** If the device must not be selectable yet
   (write test pending, Musa01's restriction), enforce it in the
   selection layer by category/connection — not just by hiding a UI
   toggle — so profiles and Select All cannot bypass it (see the RAM
   gate in `selection.cpp`).
5. **Tests.** Packet shape, parse, refusal paths, only-selected
   writes, database record, detection. Then hardware verification
   with Musa01, then update `docs/HARDWARE-MATRIX.md` and the
   database status in the same change.
6. **Restore path.** Deselect must stop commands, release ownership,
   and restore previous/firmware-default lighting where supported —
   or surface a clear warning. Deselect never means "RGB off",
   never resets/erases firmware, never touches unrelated settings
   (DPI, buttons, profiles on peripherals are never touched).

## Safety rules (non-negotiable)

From `PROJECT-SPEC.md` and Musa01's standing restrictions. These are
enforced in code, not just documented:

- **RAM:** out of scope and not shown in the UI. No test, no SMBus
  write, no PawnIO, no admin service — until Musa01 himself says
  so. RAM select is disabled in the selection layer; the gate does
  not open on status change or via profile. The detection engine
  never probes SMBus records.
- **Unknown hardware** never receives an unverified command.
  Unsupported devices are detected and labelled, never written to.
  Only detected devices are shown in the UI.
- **Vendor software** (MSI Center, Armoury Crate, iCUE, Synapse, ...)
  is never terminated, disabled, or uninstalled by N/RGB — there is
  no code path for it. Conflict handling is device-level safe mode:
  stop writes, cancel queue, release ownership, attempt restore,
  show the panel, wait for the user (Check Again, then manual
  re-select; no silent auto-recovery).
- **No concurrent writes** to the same hardware; ownership is
  detected before writing. MSI Center merely running is not a
  conflict — verified control or unknown ownership is.
- **No BIOS changes**, no arbitrary firmware modification, no
  unsupported register writes, no unsafe driver installs. 5V ARGB
  vs 12V RGB must be identified correctly before any command.
- **Bounded retries** with backoff; no infinite retry loops.
  Communication timeouts and USB disconnects recover cleanly.
- **Honesty:** no fake detection (ARGB header occupancy cannot be
  detected electrically — the UI says so), no invented header count
  (headers shown = headers detected; zero detected = none shown),
  "RGB ON" only on real CONTROL ACTIVE, resource targets
  (idle 30–60 MB memory, 0–1% CPU) are targets until benchmarked.
- **Offline & light:** no Electron/web runtime, no cloud, no
  account, no telemetry, no continuous polling; hardware-side
  animation preferred so background CPU/memory stays near zero.
- **Startup/tray:** optional and off by default; installing must
  not enable autostart, tray or a desktop shortcut by itself.
- Unrelated personal files/projects are never modified by this
  project.

## OpenRGB / licensing note

OpenRGB is a research reference for documented compatibility and
protocols only. It is **GPL-2.0** licensed: no OpenRGB code is copied
or linked into N/RGB, and none will be without an explicit licensing
decision for the app (copying/linking GPL code would impose GPL
obligations on the whole product). An optional SDK bridge backend may
be evaluated later, only after approval and a license review.
Protocol knowledge from public documentation is re-implemented in
original code, as was done for the AURA and mouse drivers.

N/RGB itself is licensed under GPL-3.0; see the `LICENSE` file and
`docs/RELEASE-NOTES-v0.9.0.md` for the copyright and credit terms.

## Packaging

- Installer: `installer/NRGB.nsi` (NSIS, current v0.9.0 build) and
  `installer/NRGB.iss` (Inno Setup, earlier script) — see
  `installer/README.md`. N logo, license page, Start menu shortcut,
  uninstaller, optional desktop shortcut and optional autostart
  (both default off), no vendor app interference, no
  drivers/services.
- Portable: `portable/README.txt`.
- Version: `VERSION` file (currently 0.9.0, matching
  `CMakeLists.txt` project version — keep them in sync) and
  `CHANGELOG.md`.
