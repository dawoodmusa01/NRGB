# Universal RGB Ecosystem Controller — Project Specification (Dawood, 2026-12-12)

Ye Dawood ki bheji hui specification ka mehfooz khulasa hai. Asal spec chat
mein aayi thi; ye file us ke lazmi nuqaat ko project ke andar rakhti hai
taake har stage usi ke mutabiq ho.

## Objective
Ek complete, lightweight, professional Windows RGB control application jo
mukhtalif manufacturers ke supported RGB hardware ko ek unified interface
se control kare. Ye real working software hai, UI prototype/mockup nahi.

Priorities: hardware compatibility, stability, bohat kam RAM/CPU, hardware
damage bilkul nahi, RGB software conflicts nahi, asaan device
select/deselect, asaan configuration, persistent profiles, safe hardware
ownership aur restoration.

**Qaaida:** Koi device supported claim nahi hoga jab tak us ki asal
hardware communication aur functionality verify na ho jaye.

## Stage 1 — Software Foundation
- C++20, Qt 6 Widgets, Windows 10/11, native Windows APIs jahan zaroori.
- USB/HID communication. SMBus sirf validated, safe, supported backends se.
- JSON configuration aur profiles. Modular hardware driver architecture.
- Lightweight: Electron/web runtime/cloud service nahi. Mukammal offline.
  Koi account, internet, telemetry, ads ya cloud login nahi.
- Layers: UI, Device Detection Engine, Device Database, Hardware Driver
  Manager, RGB Effects Engine, Device Ownership Manager, Conflict
  Detection Engine, Profile Manager, Configuration Manager, Recovery aur
  Logging Engine.
- Har hardware backend isolated; ek driver fail ho to poori app crash nahi.
- OpenRGB ke documented compatibility/protocol ecosystem ko research
  reference ke tor par evaluate karna hai: SDK/reusable components,
  licensing aur technical suitability pehle jaanchna, code blindly copy
  nahi karna.

## Stage 2 — Universal Hardware Support
Modular compatibility: motherboards (ASUS Aura, MSI Mystic Light,
Gigabyte RGB Fusion, ASRock Polychrome, 5V 3-pin ARGB, 12V 4-pin RGB),
RAM (DDR4/DDR5 RGB: Corsair, G.Skill Trident Z, Kingston Fury, TeamGroup,
ADATA XPG), GPUs (ASUS ROG/TUF, MSI, Gigabyte AORUS, Sapphire Nitro+,
PowerColor), peripherals (keyboards, per-key, mice, mousepads, headsets,
speakers, microphones, controllers), cooling/case (ARGB fans, case
lighting, AIO, pump, LED strips, fan controllers, LCD).
Manufacturers: ASUS, MSI, Gigabyte, ASRock, Corsair, Logitech, Razer,
SteelSeries, HyperX, Cooler Master, NZXT, Lian Li, Thermaltake, DeepCool.

Brand support = universal model support nahi. Hardware database mein:
manufacturer, exact model, revision, category, connection type, USB
VID/PID, supported effects, LED count, zone count, brightness/speed
support, save/restore capability, firmware limitations, known issues,
driver version, compatibility status.

Statuses: `FULLY SUPPORTED`, `PARTIALLY SUPPORTED`, `DETECTED ONLY`,
`UNSUPPORTED`, `CONFLICT DETECTED`, `UNKNOWN HARDWARE`.
Unknown device ko unverified command kabhi nahi bhejna.

## Stage 3 — Device Selection (lazmi core feature)
Har detected device ka individual Select/Deselect control.
- Select: exclusive ownership jahan zaroori, configuration available,
  global sync mein shamil, selection profile mein save.
- Deselect: RGB commands foran band, ownership release, previous ya
  firmware-default lighting restore jahan supported, lighting bila wajah
  off nahi, device reset/firmware erase nahi, unrelated settings nahi
  chhedna, manufacturer software mein dakhal nahi. Restoration supported
  na ho to wazeh warning.
- Select All / Deselect All, category select/deselect, individual,
  selection save/restore, auto detection, hot-plug, disconnect recovery.
- Wazeh ON/OFF interface, ambiguous state nahi.

## Stage 4 — RGB Effects Engine
Static, Rainbow, Breathing, Wave, Color Cycle, Gradient, Flash, Strobe,
Pulse, Meteor, Reactive, Temperature-based, Music Sync, Custom.
Har effect sirf device ke supported settings dikhaye. Global: color
picker, HEX/RGB input, brightness 0–100%, speed 0–100%, direction, color
count/sequence, LED zones, individual LED jahan supported. Per-device aur
synchronized effects. Animation CPU na khaye; hardware-side animation
preferred.

## Stage 5 — MSI aur Software Conflict Protection (strict)
Conflicts detect karna: MSI Center, Mystic Light, Armoury Crate, ASUS
Aura Services, Gigabyte Control Center, RGB Fusion, ASRock Polychrome,
Corsair iCUE, Logitech G HUB, Razer Synapse, SteelSeries GG, Cooler
Master MasterPlus+, NZXT CAM, Windows Dynamic Lighting, doosri RGB apps.
Rules:
1. Manufacturer software chupke se terminate kabhi nahi.
2. MSI Center uninstall/disable kabhi nahi.
3. Motherboard BIOS settings kabhi change nahi.
4. Unrelated manufacturer services disable nahi.
5. Ek hi hardware par concurrent writes kabhi nahi.
6. Likhne se pehle existing ownership detect karna.
7. Device-level conflict notifications.
8. Safe read-only mode.
9. Official vendor bridges sirf documented/available hon to.
10. Verified testing ke baghair conflict-free simultaneous operation ka
    waada nahi.
MSI Center ke wo functions chalte rahen jo explicitly supported
ownership mechanism se transfer na hue hon. Conflict Manager: app name,
conflicting process/service, affected device, reason, current owner,
available resolution, safe recovery. Ek device conflict ho to baaki
independent devices controllable rahen; poori app block na ho.

## Stage 6 — User Interface
Premium, clean, modern dark interface. Navigation: Dashboard, Devices,
Lighting, Effects, Profiles, Compatibility, Settings, Logs.
Dashboard: motherboard info, connected/selected/conflict counts, current
profile/effect, quick brightness. Devices: har device card (image/icon,
manufacturer, model, connection, detection status, selection control,
RGB status, supported effects, conflict status). Lighting: global +
individual controls, picker, brightness, speed, effect. Profiles:
create/rename/duplicate/delete/import/export/default/auto-restore.
Settings: start with Windows (optional), minimize to tray, start
minimized, auto detection, auto profile loading, background mode,
hardware access permissions, logging level, reset settings.
UI mein unnecessary animations nahi.

## Stage 7 — Profile aur Restoration
Profiles store karen: device identification, selection state, effect,
colors, brightness, speed, direction, LED zones, supported settings.
Atomic file writes, load se pehle validation, automatic backups, corrupt
profile par previous valid recovery, user config chupke se overwrite nahi.
Shutdown par animations band, ownership release, lighting restore jahan
supported, config safe save. Restart par detect, selection restore,
ownership check, profiles load, lighting sirf validation + ownership ke
baad apply.

## Stage 8 — Resource Optimization
Targets (claim nahi, benchmark se sabit honge): idle RAM 30–60 MB,
idle CPU 0–1%. Unnecessary background services nahi, continuous polling
nahi, event-driven detection, USB polling limited, efficient animation
timers, hardware-side effects, unnecessary disk writes nahi, multiple
devices ke saath responsive. Actual RAM/CPU napna hai; target ko achieved
report nahi karna baghair benchmark ke.

## Stage 9 — Safety aur Recovery
Hardware-specific command validation, 5V/12V sahi pehchan, blind SMBus
writes nahi, arbitrary firmware modification nahi, unsupported register
writes nahi, unsafe driver install nahi, automatic BIOS modification
nahi, USB disconnect recovery, communication timeout, driver crash
isolation, configuration rollback, safe shutdown, detailed error logging.
Failure par infinite retry loop nahi; bounded retries + backoff.

## Stage 10 — Testing aur QA
Interface sahi dikhna completion nahi. Test suite: detection, individual
select/deselect, Select All, Deselect All, default restoration, profile
save/load, restart restoration, USB disconnect/reconnect, ownership
conflicts, MSI Center coexistence, Armoury Crate coexistence, effects,
brightness/speed, multiple simultaneous devices, long-duration stability,
config corruption recovery, high device counts, Windows startup/shutdown,
low-resource performance. Asal physical hardware par test jahan mumkin;
mock devices sirf unit tests ke liye, compatibility ka saboot nahi.
Hardware compatibility test matrix. Tests weaken/remove/skip nahi karne.
Har failed test document hoga.

## Stage 11 — Development Workflow
Complete stages mein kaam. Har stage: existing project inspect, technical
plan, complete stage implement, tests, failures inspect, confirmed defects
fix, regression tests, stage report, phir ruk kar approval ka intezaar.
Unrelated changes nahi. Separate project directory. Noor SOUL/MEMORY/
IDENTITY files modify nahi karni. Unrelated projects overwrite nahi.
Unimplemented functionality complete claim nahi karni.

## Stage 12 — Final Delivery
Complete source, working Windows application, release executable, portable
version agar practical, installer, uninstaller, hardware compatibility
database, driver/backend documentation, user manual, developer
documentation, test reports, known limitations, performance benchmarks,
version information. Final report: (1) benefits/completed features,
(2) losses/limitations/remaining risks, (3) kya change hua aur agla plan.

## Final Acceptance
Stable, lightweight, safe, modular, genuinely functional. Fake detection
nahi, fake compatibility claims nahi, doosri RGB software ka forced
takeover nahi, uncontrolled hardware writes nahi, MSI Center automatic
disable nahi. Select/deselect reliably kaam kare. Universal compatibility
tab tak declare nahi jab tak hardware verify na ho.

**Workflow qaaida:** Stage 1 se shuru, Stage 1 mukammal karke approval ke
liye rukna hai. Approval ke baghair agla stage nahi.

## Dawood ki khaas pabandiyan (is project par)
- RAM par test bilkul nahi jab tak Dawood khud na kahe. RAM/SMBus par
  koi likhai nahi, PawnIO install nahi, admin service nahi — jab tak wo
  na kahe.
- Virus na ho, glitch na ho, low resource, kisi app se conflict na bane.
- Proper application: install/uninstall wala hisaab.
- Har device select/deselect tick lazmi.
- Multiple ARGB headers alag alag; auto-detect halat jahan asal mein
  parha ja sake, andaza nahi.
