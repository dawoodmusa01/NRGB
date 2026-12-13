# N/RGB

**N/RGB** is a lightweight, fully offline Windows RGB controller by
**Musa01**, built to control motherboard onboard RGB and ARGB headers
without the weight of Armoury Crate or SignalRGB: no account, no
internet connection, no telemetry, no ads, and no continuous polling.
Devices are written to only when a change is applied, there is a
single running instance, and the app installs and uninstalls cleanly.

> **Motherboard support:** Currently works with ASUS motherboards only. Support for other motherboards is coming soon.
>
> **Universal ecosystem (v1.0.0):** synchronization engine (global,
> custom groups, RAM+motherboard, fans+strips, pause/resume),
> advanced effects with per-device capability mapping, custom effect
> designer, device intelligence, conflict manager and Gaming/Movie/
> Work/Idle profile presets — software-tested; hardware sync only
> reaches devices with a verified control path, unsupported devices
> are shown as not synchronized. See `docs/ECOSYSTEM-SYNC-REPORT.md`.
>
> **RGB RAM (v1.0.0):** modules are detected per DIMM (SMBIOS)
> with honest status per brand — CORSAIR COMPATIBLE via the iCUE
> SDK path, most others DETECTED ONLY, none VERIFIED yet. No
> SMBus write is sent until a protocol is verified and physically
> tested. See `docs/RAM-COMPATIBILITY-MATRIX.md`.

> **Honest status (v1.0.0):** the software is
> implemented and covered by unit and fake-controller simulation
> tests, but changing colours on real hardware has **not** been
> visually verified yet and no PC hardware test has been done for
> this build. Read the status words below exactly as written —
> *implemented*, *software-tested* and *hardware-verified* are three
> different claims, and only the first two are made for colour
> control. See `docs/KNOWN-LIMITATIONS.md`.

## Devices and honest status

Status words used in this project, never blurred:

| Claim | Meaning |
|---|---|
| Implemented | The code path exists. |
| Software-tested | Unit / mock / fake-controller simulation tests pass. This proves software behaviour, **not** hardware compatibility. |
| Hardware-verified | Proven on the real device, visually confirmed, with a date in `docs/HARDWARE-MATRIX.md`. |
| Identification record | A VID/PID is recognised from public identification data. Identification is **not** support; no command is ever sent. |


Detection is dynamic: **only devices that are actually detected are
shown**, and every device or header can be selected or deselected
individually. Only selected devices are changed.

- **Motherboard onboard RGB** — ASUS TUF B850M-E WiFi, AURA USB
  controller `0B05:19AF`, firmware `AULA3-AR32-0309`, verified by a
  read-only probe (firmware and config table). It has its own
  select/deselect toggle.
- **ARGB headers** — **3 ARGB channels read from the config table**
  during that probe on this motherboard (channel discovery is
  hardware-verified; lighting a header and seeing the colour is
  not yet).
  The header count is read from the controller's config table during
  the probe (channel discovery), so the UI shows exactly as many
  headers as are detected (1 detected shows 1, 4 detected shows 4);
  there is never a fixed, assumed count. Each header has its own
  toggle, and only a selected header changes. Fans and LED strips are
  controlled through these motherboard ARGB headers.
  - Header occupancy cannot be detected: the controller reports how
    many headers exist, but the ARGB data line is one-way, so whether
    a fan or strip is plugged into a given header cannot be read
    back. The UI says so plainly instead of guessing.
- **Mouse** — Glorious Model O `258A:0036`: **detected only**. Reading
  its configuration is verified (effect=1, rainbow; 520-byte report),
  but lighting writes are disabled because the mouse stores settings
  in EEPROM. The lighting write test is still pending and will only
  be done with Musa01 present; until then no command is sent to it.
- **Keyboard** — Bloody MS68 `1956:BA11`: **unsupported** (its protocol
  is not documented). It is listed with an UNSUPPORTED note and never
  receives a command.
- **RAM** — **out of scope**. RAM is not shown in the UI and is not
  controlled. There are no RAM/SMBus writes, no PawnIO installation,
  and no admin service for RAM access.

## Universal backends (Phase 3)

Every brand sits behind one modular backend registry: ASUS, MSI,
Gigabyte, ASRock, Colorful, Biostar, NZXT and all existing database
families — 43 backends with honest labels (SUPPORTED / PARTIALLY
SUPPORTED / DETECTED ONLY / UNSUPPORTED / COMPATIBLE
(identification only) / UNKNOWN). Only the verified ASUS AURA
`0B05:19AF` controller is PARTIALLY SUPPORTED and may receive a
command; Colorful and Biostar are UNKNOWN research slots; the rest
are identification-only and never receive commands. In short: Currently works with ASUS motherboards only. Support for other motherboards is coming soon. No vendor SDK
DLL is bundled (no redistribution licence verified). 5V ARGB
(3-pin, addressable) and 12V RGB (4-pin, analog) are separate types
and are never interchanged. Full backend table, SDK licensing
check and security policy: `docs/BACKENDS-AND-SDK.md`.

## Effects

Two different catalogues exist; do not confuse them:

- **AURA hardware modes** (what the verified motherboard controller
  itself can run): Off, Static, Breathing, Flashing, Spectrum Cycle,
  Rainbow, Spectrum Breathing, Chase Fade, Spectrum Chase Fade,
  Chase, Spectrum Chase, Wave, Chase Rainbow Pulse, Random Flicker
  and Music, plus a per-LED direct-frame builder in the driver core.
  These run on the controller, so there is no background CPU cost.
  Every one is `tested=false` — implemented and simulation-tested,
  **none hardware-verified yet**. They will be tested one by one on
  the PC with the owner present, and any that glitches will be
  removed. There is no verified speed byte, so speed is never
  claimed for these modes.
- **Generic effects-engine descriptors** in the core (Static,
  Rainbow, Breathing, Wave, Color Cycle, Gradient, Flash, Strobe,
  Pulse, Meteor, Reactive, Temperature, Music, Custom, Off) are a
  software catalogue for future drivers. Reactive/Temperature would
  need continuous polling/streaming and are **not** offered as
  working hardware effects in this build.

Colour selection and brightness are implemented for the modes that
use a colour. A "Restore default" action returns the controller to
the AURA default rainbow (implemented; restore on real hardware is
part of the pending visual test).

## Per-device selection

Every detected device and ARGB header has an individual
select/deselect toggle, plus Select All / Deselect All. Selecting a
device takes exclusive ownership where required and includes it in
global sync; deselecting stops commands to it immediately, releases
ownership, and restores the previous or firmware-default lighting
where supported. Deselecting never turns RGB off without reason and
never resets a device or erases firmware. If restoration is not
supported, the UI shows a clear warning instead of claiming success.

## Conflict protection and MSI safe mode

N/RGB never fights other RGB software for the same hardware:

- **MSI safe mode:** MSI Center merely running is not a conflict. Only
  a verified conflict or unknown ownership (for example, MSI Mystic
  Light actually controlling a device) puts that device into SAFE
  MODE: writes to it stop, queued writes are cancelled, ownership is
  released, restoration is attempted and reported truthfully
  (Confirmed / Unconfirmed / Unsupported), and a SAFE MODE panel with
  a "Check Again" action is shown. Other, independent devices keep
  working. After a conflict clears, the device stays deselected until
  the user selects it again; ownership is never taken back
  automatically.
- Vendor software is never closed, disabled, or uninstalled, BIOS
  settings are never changed, and two apps never write to the same
  hardware at the same time.
- **MSI Afterburner companion:** MSI Afterburner (and RTSS) is a
  monitoring/overclocking tool, not an RGB controller, so it is never
  treated as an RGB conflict. N/RGB is designed to run alongside it
  without interfering with monitoring, overlays, or games.

## Motherboard safety

Motherboard safety is strict and comes first. Before every command,
the device identity, status, ownership, conflict state, effect,
brightness/speed limits, LED count, payload, and voltage (5V ARGB vs.
12V analog) are validated; if identification is not certain, the
command is refused and the hardware is not touched. On any error,
timeout, unexpected response, conflict, or doubt about ownership,
queued writes for the affected device are cancelled, ownership is
released where safe, and the issue is logged. An external RGB-vendor
conflict (including a verified MSI Mystic Light conflict) or unknown
ownership puts **only the affected device** into SAFE MODE; independent
devices continue working. N/RGB never closes, disables, or uninstalls
MSI Center or any other vendor software.

A separate, stricter rule applies to a **motherboard-controller hardware
transport/protocol safety fault**: because onboard RGB and ARGB headers
share one controller, that class of fault halts all motherboard-controller
writes with no automatic retry. This is not triggered merely because
MSI Center is running or because another independent peripheral has a
conflict. Recovery requires explicit user confirmation after ownership
is verified. Unknown devices never receive unverified commands, and no
compatibility is claimed for hardware that has not been verified.

## Tray and startup

The system tray and startup options are **optional and off by
default**. Installing N/RGB turns nothing on by itself, and the
installer's autostart checkbox is unchecked by default. In Settings,
the user can enable "Start with Windows", "Start Minimized",
"Minimize to Tray", and "Background Mode" individually; the HKCU Run
registry entry follows those settings and is removed when startup is
turned off or the app is uninstalled. When the tray icon is enabled,
it shows the current state (green: running, orange: safe mode, red:
stopped), with a right-click menu (Open / Effects / Exit) and
double-click to restore the window.

## Interface

The dashboard follows Musa01's approved minimal layout: dark navy,
N logo with the N/RGB name, a sidebar (Home / Settings /
About), a top status bar (system status, selected devices x/total,
active profile), a Devices card, and a Lighting Control card (effect
dropdown, color picker, brightness %, speed %). Device names in the
UI are generic (Motherboard, ARGB Header 1, Mouse, Keyboard); exact
model names live only in the device database and logs. "RGB ON" is
shown only when control is actually active, never on selection alone.
Details: `docs/nrgb-ui-safe-mode.md`, report: `NRGB-UI-REPORT.md`,
plan: `NRGB-UI-PLAN.md`.

## How it works

The core is C++20 with native Windows HID APIs (SetupAPI + hid.dll) —
no third-party driver and no administrator rights required. The
**shipped Windows app is the standalone Win32 UI** (`NRGB.exe`, plus
`NRGB-core.exe`, a console core check): no Qt and no third-party
DLLs. An optional Qt 6 Widgets UI target also exists; it builds only
where Qt6 is found and is staged separately (`dist\windows-qt\`) so
it can never overwrite the standalone build. The hardware driver
layer is isolated, so one driver failing cannot crash the whole
app. A Python prototype (`src/noor_argb.py`, `src/devices.py`,
`src/hidwin.py`, standard-library tkinter GUI) was used for the
initial probe work.

Builds: `build_windows_release.bat` on Windows (Release by default,
`Debug` and optional `qt` arguments), or a MinGW-w64 cross-build
from Linux — the shipped EXE is statically linked, so a genuine
standalone Windows `.exe` can be produced on Linux. See
`BUILD-WINDOWS.txt`. The version comes from the root `VERSION`
file.

Installation is per-user (`%LOCALAPPDATA%\Programs\NRGB`) with a
Start menu shortcut and a Settings uninstall entry, via either
installer script (`installer/NRGB.nsi` or `installer/NRGB.iss`;
ship one). The license page comes first; desktop shortcut and
"Start with Windows" are optional and off by default; uninstalling
keeps user settings/profiles. A portable folder package is staged
in `dist\portable\NRGB\`.

## Testing status

- **Hardware-verified:** AURA probe (firmware + config table) on the
  PC: onboard RGB plus 3 ARGB channels. Mouse configuration read.
  Keyboard presence detection. Nothing else is hardware-verified.
- **Software-tested:** unit, mock and fake-controller simulation
  tests cover selection, safe mode, conflict handling, effects
  packet building, tray/startup, profiles and motherboard safety.
  Mock/simulation tests are not proof of hardware compatibility.
- **Implemented, not hardware-verified:** sending colours/effects
  to the verified AURA controller, per-header colour overrides,
  deselect restore, hot-plug handling on real USB.
- **Still pending:** visual confirmation of colour changes on the
  real motherboard and fans (with the owner present; no PC test
  has been done for this build), the mouse lighting write test,
  real MSI hardware validation of safe mode, and a Defender scan
  of the built installer before it is given to anyone. Until the
  visual test passes, no device is called "fully supported" and
  effects stay marked test-pending.

## License

Copyright (C) 2026 Dawood Musa

N/RGB is licensed under the **GNU General Public License v3.0**
(GPL-3.0). See the [LICENSE](LICENSE) file for the full text.

- You may use, study, share, and modify this code.
- If you use or redistribute this code, you **must keep the copyright
  notice and give credit to Dawood Musa** — you may not present this
  work as your own.
- If you distribute a modified version, it **must stay open source
  under this same GPL-3.0 license**, with its source code available.
- This software comes with no warranty.


## Repository layout (v1.0.0)

- `electron-app/` — Electron + Next.js interface (the approved design).
- `backend-src/` — editable native C++20 backend source (CMake); the backend binary is reproducible from this source.
- `docs/` — compatibility matrices, SDK research, safety and test reports.

Build on Windows with `build-windows.ps1` (see `BUILD-WINDOWS.txt`).
