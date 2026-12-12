# N/RGB — Known Limitations

Version 0.9.0 · 2026-12-12 · Owner: Musa01

This file states everything N/RGB does **not** do yet, or that has
not been verified yet. An item is removed from here only after a
real test, with its date.

## Hardware testing is still pending

- Changing colour/effect on real hardware and confirming it
  visually is **still pending** with Musa01 present; no PC testing
  was done for the complete-software build, by the owner's order.
  The AURA probe (firmware + config table, 3 ARGB headers) and the
  mouse config read are verified; nothing beyond that is claimed.
- The UI shows exactly as many headers as are detected; if none
  are detected, none are shown — a fixed count is never displayed.
  Only detected devices are shown at all.
- The Qt6 UI still needs its real Windows build and a visual
  comparison against the layout photo. The UI code and dashboard
  model are tested; the screen has not been inspected yet.
- The Windows HID transport (`hid_transport_win.cpp`) has not been
  compile-verified under MSVC (development was on Linux). A Windows
  build claim comes only after the PC build.
- Scan the installer with Windows Defender (or your antivirus)
  before installing. The portable package still has to be assembled
  and checked from a verified build.
- Resource targets (idle memory 30–60 MB, CPU 0–1%) are only
  targets — benchmarking happens on the real Windows app; nothing
  is claimed yet.

## Device limitations

- **Identification is not support.** The database holds 494
  identification records plus a 387-entry research catalog
  (133 manufacturers), built clean-room from published protocol
  facts. Only the verified ASUS AURA 0B05:19AF controller may
  receive commands. Everything else is DETECTED ONLY, UNSUPPORTED
  or UNKNOWN HARDWARE and receives no commands — there is no claim
  of universal compatibility, and brand support is not model
  support. The Glorious Model O mouse is DETECTED ONLY, the Bloody
  MS68 keyboard is UNSUPPORTED, and RAM is out of scope.
- **RAM is not controlled and not shown.** RAM is out of scope:
  Musa01's restriction is that until he himself says otherwise,
  there is no RAM test, no SMBus write, no PawnIO and no admin
  service. RAM does not appear in the device list, and RAM select
  is disabled in code; it does not open via profile or Select All.
- **The keyboard is unsupported.** The Bloody MS68 protocol is not
  documented; a capture plan exists but the capture is still
  pending (half a day or more, outcome not guaranteed). The
  keyboard receives no commands.
- **The mouse is read-only.** Config read is verified; writing
  colours is not implemented because it writes EEPROM. The write
  test will be done with Musa01 present; until then mouse select
  is disabled.
- **ARGB header occupancy cannot be detected.** Whether a fan or
  strip is plugged into a header cannot be determined electrically
  (the data line is one-way). The UI says "could not be detected"
  plainly; confirmation is done by changing the colour yourself.
- **All effects are "test pending".** The 15 AURA hardware modes
  are in the catalogue; none is confirmed on real hardware. Any
  that glitches will be removed. Music mode normally received its
  audio feed from Armoury Crate — on its own it may do nothing;
  the test will tell.
- **There are no Reactive / Temperature effects** — they need
  continuous polling/streaming, which goes against the
  low-resource promise. A per-LED direct-frame packet builder and
  per-header colour overrides exist in the driver core and are
  simulation-tested, but there is no per-LED / per-key UI yet, and
  neither has been visually confirmed on real hardware.
- **GPU, AIO, fan controller, headset, mousepad, etc.** — no
  verified support; all are unknown in the research catalog. The
  HyperX headset is audio only in this project, with no RGB claim.

## Conflict / safe-mode limitations

- The MSI safe-mode logic is verified by mock unit tests; it has
  not been tested on real MSI hardware (Musa01's PC has no MSI
  board).
- The real ownership check behind "Check Again" still has to be
  verified on the PC backend; until then the UI reports unknown
  ownership and safe mode stays in place — no false "it is free"
  claim is made.
- N/RGB never closes, disables or uninstalls a vendor app (MSI
  Center, Armoury Crate, iCUE, Synapse, etc.), and simultaneous
  control is never promised — on conflict the device enters safe
  mode while the other devices keep working.
- On deselect, the previous/default lighting is restored where
  supported; where it is not supported or fails, a warning is
  shown — restoration is not guaranteed on every device.

## Software limitations

- The profile system foundation exists (selection save/restore,
  Default profile, recovery from the previous valid copy if the
  file is corrupt), but the full UI for creating, renaming,
  importing and exporting profiles is not built yet.
- Startup and tray behaviour are optional and off by default; the
  installer options for the desktop shortcut and "Start with
  Windows" are also off by default.
- The path for sending a command to an unknown device is closed in
  code — a new device works only once it has a verified record and
  a driver. That is a safety feature, but it also means new
  hardware does not get support immediately.
- Mock devices exist only in unit tests (166/166 passing,
  2026-12-12); they are not evidence of hardware compatibility.
- No OpenRGB code is included (GPL-2.0; it will not be copied or
  linked without a licensing decision) — so OpenRGB's device list
  is not N/RGB's support list.
- The app is for Windows 10/11; there is no Linux/macOS version
  (the core library is tested there, but the hardware transport is
  Windows-only).
