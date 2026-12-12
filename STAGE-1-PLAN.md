# Stage 1 — Technical Implementation Plan

## Existing project inspection (2026-12-12)
The Python prototype is in `src/`: `noor_argb.py` (447 lines, tkinter GUI,
tray, install/uninstall, settings), `devices.py` (243 lines, ASUS AURA
0B05:19AF channels/headers/effects, Glorious Model O 258A:0036 config
read, Bloody MS68 1956:BA11 presence), `hidwin.py` (290 lines, Windows
HID via ctypes), `probe.py`, `aura_test.py`.
Verified status per the README: AURA probe firmware `AULA3-AR32-0309`,
3 ARGB channels; mouse config read verified (effect=1, 520-byte report),
writing disabled; no keyboard support; RAM tick disabled, testing prohibited.
The visual colour-change test, installer build, and Defender scan remain
pending until power returns. The PC is off, so hardware testing is not
currently possible.

## Architecture (C++20 + Qt 6 Widgets)
```
cpp/
  include/urgb/   public interfaces (core, Qt-free)
  src/            core implementation
  app/            entry point; Qt Widgets UI when Qt6 is available, otherwise console
  tests/          unit tests (mock devices only here)
data/             device-database.json (verified entries only)
docs/             backend notes
```
The core library does not depend on Qt, so unit tests run on any machine
and the UI layer stays separate. On Windows: Qt 6 Widgets UI, native
Win32/HID (`hid.dll`/`setupapi`) backends, tray icon, single instance.

Layers and responsibilities:
- UI Layer: Qt Widgets, dark theme, Dashboard/Devices/Lighting/Effects/
  Profiles/Compatibility/Settings/Logs (completed in Stage 6).
- Device Detection Engine: event-driven enumeration (USB/HID), hot-plug
  notifications, bounded polling only where essential.
- Device Database: JSON records, exact model + VID/PID + status; never
  send a command to an unknown device.
- Hardware Driver Manager: every backend isolated; a driver exception
  does not crash the app, the error is logged, and the remaining devices
  keep running.
- RGB Effects Engine: settings validation, hardware-side modes preferred,
  software animation only where necessary and timer-bounded.
- Device Ownership Manager: select = acquire ownership, deselect =
  stop commands + release ownership + restore where supported, otherwise
  a clear warning. One device, one owner.
- Conflict Detection Engine: identification of vendor processes/services,
  device-level conflict, read-only mode. Never terminate/disable/uninstall
  MSI Center or any vendor app; never touch the BIOS.
- Profile Manager: JSON profiles, atomic write (temp + rename), backup,
  recovery of the previous valid profile on corruption, validation first.
- Configuration Manager: app settings JSON, schema version, rollback.
- Recovery/Logging Engine: structured log, bounded retries + backoff,
  disconnect recovery, safe shutdown.

## OpenRGB review (license + suitability)
- OpenRGB is GPL-2.0 (or later). Copying/linking its code into the app
  would impose GPL obligations on the app; the license decision for
  Musa01's app has not been made yet, so Stage 1 does not include
  OpenRGB code.
- The OpenRGB SDK network protocol talks to a separate process; writing
  an SDK client oneself (the protocol is documented) is a clean path
  license-wise, but it would then require running the OpenRGB background
  process, which could go against the low-resource and no-conflict promises.
- Stage 1 decision: keep OpenRGB only as a compatibility/protocol research
  reference. Write native backends (as the Python prototype ran AURA via
  direct HID). An SDK bridge will be evaluated as an optional backend in
  Stage 2, after Musa01's approval and the license decision. No code will
  be copied blindly.

## Reuse from the Python prototype
Will be reused (knowledge/protocol; the code will be rewritten in C++):
- AURA packet format, channel mapping (onboard + ARGB headers), effects
  table, and the probe/config-table parsing method.
- Device identification: VID/PID, firmware string, channel count.
- Auto-detect truth: whether something is plugged into a header cannot
  be detected.
- The RAM prohibition, mouse EEPROM caution, and keyboard unsupported status.
Will not be reused:
- The tkinter GUI, ctypes HID layer, and PyInstaller packaging — all of
  these will be replaced by C++/Qt/native equivalents.
- The Python prototype will remain in `src/` as a reference; it will not
  be deleted.

## Stage 1 deliverable on this machine
Core interfaces + implementation (JSON, logging, config/profile,
device database, ownership/conflict, driver manager, effects validation,
detection records), CMake build, unit tests. Qt6 is not on this machine
and the PC is off, so the Qt UI build and Windows hardware test will
happen on the PC after power returns. Resource targets (RAM 30–60MB,
CPU 0–1%) are not claimed yet; benchmarking will be done in Stage 10 on
the actual app.
