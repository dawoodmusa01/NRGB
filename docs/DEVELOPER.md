# N/RGB — Developer Documentation

Version 1.0.0 · 2026-12-13 · C++20, standalone Win32 UI (optional Qt 6 Widgets UI) · Windows 10/11

Owner: Musa01.

Read `PROJECT-SPEC.md` first — it is the binding specification
(stages, conflict rules, resource targets, Musa01's restrictions).
Stage reports (`STAGE-1/2/3-REPORT.md`, `NRGB-UI-REPORT.md`) record
what is actually done and verified; this file describes how to build
and extend the code without breaking its safety rules.

## Architecture

Three parts, strictly separated:

- **Core library** (`cpp/`, target `urgb_core`) — pure C++20, no Qt
  dependency, builds and unit-tests on any machine (Linux g++,
  MinGW-w64 cross-build, MSVC on the Windows PC).
- **Win32 UI** (`cpp/app/win32_main.cpp`, target `nrgb_win32`, output
  `win32/<Config>/NRGB.exe`) — **the shipped Windows app**,
  standalone: no Qt, no third-party DLLs, statically linked under
  MinGW. `cpp/app/main.cpp` (target `urgb_foundation`) ships beside
  it on Windows as `NRGB-core.exe`, a console core check.
- **Qt UI** (`cpp/app/ui_main.cpp`, target `nrgb_ui`, output
  `qt/<Config>/NRGB.exe`) — optional, built only where Qt 6 is
  found and `NRGB_ENABLE_QT_UI` is ON. It is staged separately
  (`dist\windows-qt\`) so it can never overwrite the standalone
  build; the core, the Win32 app and the tests never depend on Qt.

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
| Research catalog | `data/research-catalog.json` | 387 entries, 133 manufacturers, all `UNKNOWN HARDWARE` — research notes, **not** support claims |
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

## Build

The version comes from the root `VERSION` file — CMake reads it
(single source of truth; the NSIS installer reads the same file,
the Inno Setup `MyAppVersion` is a literal copy to keep in sync).
Warnings are on for every target (`/W4 /permissive-` on MSVC,
`-Wall -Wextra -Wpedantic` elsewhere; `-DNRGB_WARNINGS_AS_ERRORS=ON`
to make them fatal). Debug and Release outputs go to separate
`win32/<Config>/` and `qt/<Config>/` folders and never overwrite
each other.

### Windows PC (exact commands)

Prerequisites: CMake 3.20+, Visual Studio 2022 (C++ workload) or
MinGW-w64 g++ on PATH. Qt 6 Widgets is needed only for the
optional Qt UI.

```bat
build_windows_release.bat              :: Release, standalone
build_windows_release.bat Debug        :: Debug, standalone
build_windows_release.bat Release qt   :: Release + optional Qt UI
```

The script configures `build-win64\`, builds, runs CTest, and
stages `dist\windows\` (standalone `NRGB.exe` + `NRGB-core.exe`,
`data\`, `docs\`, `LICENSE`, `VERSION`, `CHANGELOG.md` — the
installer source), `dist\portable\NRGB\` (same files plus
`README.txt`), and with `qt` also `dist\windows-qt\` (Qt
`NRGB.exe` plus `windeployqt` output, kept apart from the
standalone build). For `qt`, set `CMAKE_PREFIX_PATH` if Qt is not
under `C:\Qt\6.*\msvc2022_64`. Delete `build-win64\` when
switching compiler (MSVC <-> MinGW).

Manual equivalent, standalone Release with MSVC:

```bat
cmake -S . -B build-win64 -G "NMake Makefiles" ^
      -DCMAKE_BUILD_TYPE=Release -DNRGB_ENABLE_QT_UI=OFF
cmake --build build-win64 --parallel
ctest --test-dir build-win64 -C Release --output-on-failure
```

Targets: `urgb_core` (library), `nrgb_win32` (shipped app),
`urgb_foundation` (`NRGB-core.exe` on Windows), `nrgb_ui`
(optional Qt UI), plus the test executables
(`-DNRGB_BUILD_TESTS=OFF` skips them).

### Linux (native tests + MinGW cross-build)

A genuine standalone Windows `.exe` **can** be produced from
Linux with MinGW-w64; the shipped EXE is statically linked, so it
needs no MinGW DLLs on the Windows PC:

```sh
# Native build + full test suite
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build --output-on-failure

# Windows cross-build (standalone Win32 app + core check)
cmake -S . -B build-mingw -DCMAKE_SYSTEM_NAME=Windows \
      -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ \
      -DCMAKE_BUILD_TYPE=Release -DNRGB_ENABLE_QT_UI=OFF
cmake --build build-mingw --parallel
# -> build-mingw/win32/Release/NRGB.exe and NRGB-core.exe
```

Cross-built test executables cannot run on Linux; run tests in the
native build. Copy the two cross-built EXEs into `dist/windows/`
with `data/`, `docs/`, `LICENSE`, `VERSION` and `CHANGELOG.md`
(the layout the .bat stages) before compiling an installer.

Status honesty: v1.0.0 is the final packaged build; physical colour remains UNVERIFIED until the owner Apply test. Colour/effect
sending to the verified AURA controller is implemented and
simulation-tested — not disabled — but visual confirmation on
real hardware is still pending and no PC hardware test has been
done for this build (see `docs/RELEASE-NOTES-v1.0.0.md` and
`docs/KNOWN-LIMITATIONS.md`). Implemented, software-tested and
hardware-verified are separate claims; never blur them in code
comments, docs or release text. Still to verify on the Windows
PC: MSVC compile, running the standalone app against real
hardware, the AURA colour/effect + header-count visual test, the
optional Qt UI build if it is ever shipped, and a Defender scan
of the built installer.

## Tests

```sh
ctest --test-dir build --output-on-failure
```

CTest runs every test with the **source tree as working
directory** (set in `CMakeLists.txt`): `urgb_stage456_tests` loads
`data/device-database.json` by relative path, and running it from
the build directory used to fail 17 checks on a clean build while
the same binary passed from the source directory. Stage 2/3 tests
also receive the database path as an argument. If you run a test
binary by hand, run it from the project root.

There are currently 12 CTest suites (972 checks at the Phase 3 baseline; the simulation, optimization and Phase 3 backend suites were added after earlier reviews recorded fewer). Release consistency is checked separately by `python3 tools/audit_release.py` (version copies, installer rules, data integrity, doc links). Run `ctest` for the current result instead of trusting a count in a doc. The stage-specific check counts below describe their original runs, not the aggregate current count.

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
`docs/RELEASE-NOTES-v1.0.0.md` for the copyright and credit terms.

## Packaging

- Installers: `installer/NRGB.nsi` (NSIS, output
  `dist\NRGB-Setup.exe`) and `installer/NRGB.iss` (Inno Setup 6,
  output `dist\NRGB-Setup-Inno.exe`) — see `installer/README.md`.
  Both package the staged standalone build in `dist\windows\`,
  are English only, show the license page before any choices,
  install per-user to `%LOCALAPPDATA%\Programs\NRGB` (settings
  live beside the EXE, so no Program Files / admin install), and
  offer optional desktop shortcut + optional autostart, both off
  by default. No vendor app is closed or touched, no
  drivers/services are installed, and uninstall keeps user
  settings/profiles/logs. Ship only one installer; Defender-scan
  it before sharing.
- Portable: staged by `build_windows_release.bat` into
  `dist\portable\NRGB\`; description in `portable/README.txt`.
- Version: root `VERSION` file is the single source of truth
  (CMake and the NSIS script read it). Literal copies to keep in
  sync by hand: `MyAppVersion` in `installer/NRGB.iss`,
  `cpp/app/nrgb.rc`, the About text, and a matching
  `docs/RELEASE-NOTES-v<version>.md`. History in `CHANGELOG.md`.
