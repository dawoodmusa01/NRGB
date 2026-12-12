# Universal RGB Ecosystem Controller — Project Specification (Musa01, 2026-12-12)

This is a preserved summary of the specification Musa01 sent. The
original specification arrived in chat; this file keeps its mandatory
points inside the project so that every stage follows it.

## Objective
A complete, lightweight, professional Windows RGB control application
that controls supported RGB hardware from different manufacturers
through one unified interface. This is real, working software, not a
UI prototype or mockup.

Priorities: hardware compatibility, stability, very low RAM/CPU use,
absolutely no hardware damage, no conflicts with other RGB software,
easy device select/deselect, easy configuration, persistent profiles,
safe hardware ownership, and restoration.

**Rule:** No device will be claimed as supported until its real
hardware communication and functionality have been verified.

## Stage 1 — Software Foundation
- C++20, Qt 6 Widgets, Windows 10/11, native Windows APIs where
  needed.
- USB/HID communication. SMBus only through validated, safe,
  supported backends.
- JSON configuration and profiles. Modular hardware driver
  architecture.
- Lightweight: no Electron/web runtime/cloud service. Fully offline.
  No account, internet, telemetry, ads, or cloud login.
- Layers: UI, Device Detection Engine, Device Database, Hardware
  Driver Manager, RGB Effects Engine, Device Ownership Manager,
  Conflict Detection Engine, Profile Manager, Configuration Manager,
  Recovery and Logging Engine.
- Every hardware backend is isolated; one driver failing must not
  crash the whole app.
- OpenRGB's documented compatibility/protocol ecosystem is to be
  evaluated as a research reference: its SDK/reusable components,
  licensing, and technical suitability are to be assessed first; code
  must not be copied blindly.

## Stage 2 — Universal Hardware Support
Modular compatibility: motherboards (ASUS Aura, MSI Mystic Light,
Gigabyte RGB Fusion, ASRock Polychrome, 5V 3-pin ARGB, 12V 4-pin RGB),
RAM (DDR4/DDR5 RGB: Corsair, G.Skill Trident Z, Kingston Fury,
TeamGroup, ADATA XPG), GPUs (ASUS ROG/TUF, MSI, Gigabyte AORUS,
Sapphire Nitro+, PowerColor), peripherals (keyboards, per-key, mice,
mousepads, headsets, speakers, microphones, controllers), and
cooling/case (ARGB fans, case lighting, AIO, pump, LED strips, fan
controllers, LCD).
Manufacturers: ASUS, MSI, Gigabyte, ASRock, Corsair, Logitech, Razer,
SteelSeries, HyperX, Cooler Master, NZXT, Lian Li, Thermaltake,
DeepCool.

Brand support does not mean universal model support. The hardware
database holds: manufacturer, exact model, revision, category,
connection type, USB VID/PID, supported effects, LED count, zone
count, brightness/speed support, save/restore capability, firmware
limitations, known issues, driver version, and compatibility status.

Statuses: `FULLY SUPPORTED`, `PARTIALLY SUPPORTED`, `DETECTED ONLY`,
`UNSUPPORTED`, `CONFLICT DETECTED`, `UNKNOWN HARDWARE`.
An unknown device must never be sent an unverified command.

## Stage 3 — Device Selection (mandatory core feature)
An individual Select/Deselect control for every detected device.
- Select: exclusive ownership where required, configuration
  available, included in global sync, selection saved in the profile.
- Deselect: RGB commands stop immediately, ownership is released,
  previous or firmware-default lighting is restored where supported,
  lighting is not turned off without reason, there is no device
  reset/firmware erase, unrelated settings are not touched, and there
  is no interference with manufacturer software. If restoration is
  not supported, a clear warning is shown.
- Select All / Deselect All, category select/deselect, individual
  selection, selection save/restore, auto detection, hot-plug,
  disconnect recovery.
- A clear ON/OFF interface, with no ambiguous state.

## Stage 4 — RGB Effects Engine
Static, Rainbow, Breathing, Wave, Color Cycle, Gradient, Flash,
Strobe, Pulse, Meteor, Reactive, Temperature-based, Music Sync,
Custom.
Each effect shows only the settings the device supports. Global
controls: color picker, HEX/RGB input, brightness 0–100%, speed
0–100%, direction, color count/sequence, LED zones, and individual
LED control where supported. Per-device and synchronized effects.
Animation must not consume CPU; hardware-side animation is preferred.

## Stage 5 — MSI and Software Conflict Protection (strict)
Conflicts to detect: MSI Center, Mystic Light, Armoury Crate, ASUS
Aura Services, Gigabyte Control Center, RGB Fusion, ASRock
Polychrome, Corsair iCUE, Logitech G HUB, Razer Synapse, SteelSeries
GG, Cooler Master MasterPlus+, NZXT CAM, Windows Dynamic Lighting,
and other RGB apps.
Rules:
1. Never secretly terminate manufacturer software.
2. Never uninstall or disable MSI Center.
3. Never change motherboard BIOS settings.
4. Do not disable unrelated manufacturer services.
5. Never write concurrently to the same hardware.
6. Detect existing ownership before writing.
7. Device-level conflict notifications.
8. Safe read-only mode.
9. Official vendor bridges only where documented and available.
10. No promise of conflict-free simultaneous operation without
    verified testing.
MSI Center functions that have not been transferred through an
explicitly supported ownership mechanism keep running. The Conflict
Manager reports: app name, conflicting process/service, affected
device, reason, current owner, available resolution, and safe
recovery. If one device is in conflict, the other independent devices
remain controllable; the whole app is not blocked.

## Stage 6 — User Interface
A premium, clean, modern dark interface. Navigation: Dashboard,
Devices, Lighting, Effects, Profiles, Compatibility, Settings, Logs.
Dashboard: motherboard info, connected/selected/conflict counts,
current profile/effect, quick brightness. Devices: a card per device
(image/icon, manufacturer, model, connection, detection status,
selection control, RGB status, supported effects, conflict status).
Lighting: global + individual controls, picker, brightness, speed,
effect. Profiles: create/rename/duplicate/delete/import/export/
default/auto-restore.
Settings: start with Windows (optional), minimize to tray, start
minimized, auto detection, auto profile loading, background mode,
hardware access permissions, logging level, reset settings.
No unnecessary animations in the UI.

## Stage 7 — Profiles and Restoration
Profiles store: device identification, selection state, effect,
colors, brightness, speed, direction, LED zones, and supported
settings.
Atomic file writes, validation before loading, automatic backups,
recovery to the previous valid profile if one is corrupt, and never
secretly overwriting the user's config.
On shutdown: animations stop, ownership is released, lighting is
restored where supported, and the config is saved safely. On restart:
detect devices, restore selection, check ownership, load profiles,
and apply lighting only after validation and ownership are confirmed.

## Stage 8 — Resource Optimization
Targets (not claims; they will be proven by benchmark): idle RAM
30–60 MB, idle CPU 0–1%. No unnecessary background services, no
continuous polling, event-driven detection, limited USB polling,
efficient animation timers, hardware-side effects, no unnecessary
disk writes, and responsiveness with multiple devices. Actual RAM/CPU
must be measured; a target must not be reported as achieved without a
benchmark.

## Stage 9 — Safety and Recovery
Hardware-specific command validation, correct 5V/12V identification,
no blind SMBus writes, no arbitrary firmware modification, no
unsupported register writes, no unsafe driver installation, no
automatic BIOS modification, USB disconnect recovery, communication
timeouts, driver crash isolation, configuration rollback, safe
shutdown, and detailed error logging.
No infinite retry loop on failure; bounded retries with backoff.

## Stage 10 — Testing and QA
A correct-looking interface is not completion. Test suite: detection,
individual select/deselect, Select All, Deselect All, default
restoration, profile save/load, restart restoration, USB
disconnect/reconnect, ownership conflicts, MSI Center coexistence,
Armoury Crate coexistence, effects, brightness/speed, multiple
simultaneous devices, long-duration stability, config corruption
recovery, high device counts, Windows startup/shutdown, and
low-resource performance. Test on real physical hardware where
possible; mock devices are for unit tests only and are not proof of
compatibility.
A hardware compatibility test matrix. Tests must not be weakened,
removed, or skipped. Every failed test will be documented.

## Stage 11 — Development Workflow
Work in complete stages. Each stage: inspect the existing project,
write a technical plan, implement the complete stage, run tests,
inspect failures, fix confirmed defects, run regression tests, write
a stage report, then stop and wait for approval.
No unrelated changes. A separate project directory. The Noor
SOUL/MEMORY/IDENTITY files must not be modified. Unrelated projects
must not be overwritten. Unimplemented functionality must not be
claimed as complete.

## Stage 12 — Final Delivery
Complete source, a working Windows application, a release executable,
a portable version if practical, an installer, an uninstaller, the
hardware compatibility database, driver/backend documentation, a user
manual, developer documentation, test reports, known limitations,
performance benchmarks, and version information. The final report:
(1) benefits/completed features, (2) losses/limitations/remaining
risks, (3) what changed and the next plan.

## Final Acceptance
Stable, lightweight, safe, modular, and genuinely functional. No fake
detection, no fake compatibility claims, no forced takeover of other
RGB software, no uncontrolled hardware writes, no automatic disabling
of MSI Center. Select/deselect works reliably. Universal
compatibility will not be declared until the hardware is verified.

**Workflow rule:** Start with Stage 1, complete Stage 1, and stop for
approval. No next stage without approval.

## Musa01's specific restrictions (for this project)
- Absolutely no testing on RAM until Musa01 says so himself. No
  RAM/SMBus writes, no PawnIO installation, and no admin service —
  until he says so.
- No viruses, no glitches, low resource use, and no conflicts with
  any app.
- A proper application: with a proper install/uninstall setup.
- A select/deselect tick for every device is mandatory.
- Multiple ARGB headers, each separate; auto-detection state shown
  only where it can actually be read, never guessed.
