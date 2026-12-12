# N/RGB

**N/RGB** is a lightweight, fully offline Windows RGB controller by
**Musa01**. It controls motherboard onboard RGB and ARGB headers without
the weight of Armoury Crate or SignalRGB: no account, no internet
connection, no telemetry, no ads, and no continuous polling. Devices are
written to only when a change is applied, there is a single running
instance, and the app installs and uninstalls cleanly.

## Supported devices (current state)

Detection is dynamic: **only devices that are actually detected are
shown**, and every device or header can be selected or deselected
individually. Only selected devices are changed.

- **Motherboard onboard RGB** — ASUS TUF B850M-E WiFi, AURA USB
  controller `0B05:19AF`, firmware `AULA3-AR32-0309`, verified by a
  read-only probe (firmware and config table). It has its own
  select/deselect toggle.
- **ARGB headers** — **3 ARGB headers verified** on this motherboard.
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

## Effects

The effects engine provides **14 effects** — Static, Rainbow,
Breathing, Wave, Color Cycle, Gradient, Flash, Strobe, Pulse, Meteor,
Reactive, Temperature, Music, and Custom — plus Off, color selection,
brightness, and speed. Where the controller supports a hardware mode,
the effect runs on the controller itself rather than being streamed
by software, so there is no background CPU or RAM cost. An effect that
has not yet been tested on real hardware is marked "testing pending"
in the UI; effects will be tested one by one on the PC, and any that
glitches will be removed. A "Restore default" button returns the
controller to the AURA default rainbow.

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
triangle logo with the N/RGB name, a sidebar (Home / Settings /
About), a top status bar (system status, selected devices x/total,
active profile), a Devices card, and a Lighting Control card (effect
dropdown, color picker, brightness %, speed %). Device names in the
UI are generic (Motherboard, ARGB Header 1, Mouse, Keyboard); exact
model names live only in the device database and logs. "RGB ON" is
shown only when control is actually active, never on selection alone.
Details: `docs/nrgb-ui-safe-mode.md`, report: `NRGB-UI-REPORT.md`,
plan: `NRGB-UI-PLAN.md`.

## How it works

The core is C++20 with a Qt 6 Widgets interface on Windows 10/11 and
native Windows HID APIs (SetupAPI + hid.dll) — no third-party driver
and no administrator rights required. The hardware driver layer is
isolated, so one driver failing cannot crash the whole app. A Python
prototype (`src/noor_argb.py`, `src/devices.py`, `src/hidwin.py`,
standard-library tkinter GUI) was used for the initial probe work.
Installation is per-user (`%LOCALAPPDATA%\Programs\NRGB`) with a Start
menu shortcut and a Settings uninstall entry; the installer and
uninstaller are proper, single-package setups.

## Testing status

- AURA probe (firmware + config table) verified on the PC: onboard RGB
  plus 3 ARGB channels.
- Mouse configuration read verified; mouse lighting write test
  pending (see above).
- Unit and mock tests cover selection, safe mode, conflict handling,
  effects, tray/startup, and motherboard safety. Mock tests are not
  proof of hardware compatibility.
- Visual confirmation of color changes on the real motherboard and
  fans, the Qt/Windows build, the installer build, and a Defender
  scan are still to be done on the PC. Until then, effects are marked
  "testing pending" and no unverified claim is made.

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
