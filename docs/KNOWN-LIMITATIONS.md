# N/RGB — Known Limitations

Version 1.1.0 · 2026-12-13 · Owner: Musa01

This file states everything N/RGB does **not** do yet, or that has
not been verified yet. An item is removed from here only after a
real test, with its date.

Status words, never blurred: **implemented** (code exists),
**software-tested** (unit/mock/fake-controller simulation tests
pass — software behaviour only, not hardware compatibility),
**hardware-verified** (proven on the real device, visually
confirmed, dated in `docs/HARDWARE-MATRIX.md`). Identification
records are none of these: a recognised VID/PID is not support.

## v1.1.0 limitations (current)

- Streamed effects are implemented and software-tested but
  **NOT VERIFIED** on real hardware yet (owner Apply test).
- PRIME X570-P / X570-P/CSM / X570-PRO / X570-PRO/CSM profiles
  are **COMPATIBLE** from published specs; physical test, exact
  controller VID/PID and onboard zones are NOT VERIFIED and
  control is disabled.
- GPU (including EVGA GeForce GTX 960) is **DETECTED ONLY**;
  most GTX 960 models have no addressable RGB and no
  safe/official lighting protocol is verified.
- MSI/Gigabyte/ASRock DETECTED ONLY, Colorful NOT VERIFIED,
  RAM DETECTED ONLY, 12V DETECTED ONLY. No blind SMBus writes.
- WebView2 host NOT BUILT / NOT MEASURED (no SDK here); Electron
  ~226 MB of 227.7 MB total on the owner's PC; 100 MB not
  claimed. Windows RAM/CPU/startup/apply NOT MEASURED.
- Compatibility statuses are exactly VERIFIED / COMPATIBLE /
  DETECTED ONLY / UNSUPPORTED / NOT VERIFIED.

## Motherboard support

- **Currently works with ASUS motherboards only. Support for other motherboards is coming soon.** Other brands in the database are identification
  only today and never receive commands.

## Hardware testing is still pending

- Changing colour/effect on real hardware and confirming it
  visually is **still pending** with Musa01 present; no PC
  hardware test has been done for this build. Colour/effect
  sending to the verified AURA controller is implemented and
  simulation-tested — it is not disabled — but it is not
  hardware-verified, so treat applying a colour as an experiment
  until the visual test passes. The AURA probe (firmware + config
  table, 3 ARGB channels) and the mouse config read are
  hardware-verified; nothing beyond that is claimed.
- The UI shows exactly as many headers as are detected; if none
  are detected, none are shown — a fixed count is never displayed.
  Only detected devices are shown at all.
- The shipped app is the standalone Win32 UI (no Qt). The optional
  Qt 6 Widgets UI target is separate, builds only where Qt6 is
  found, and still needs its own Windows build and visual check;
  it is not the shipped build and must not be staged over it.
- The Windows HID transport (`hid_transport_win.cpp`) is
  cross-compiled with MinGW-w64 from Linux into the standalone
  EXE; an MSVC compile on the Windows PC and running the app
  against real hardware there are still pending. Cross-compiling
  proves the code builds for Windows, not that it controls
  hardware correctly.
- Scan the installer with Windows Defender (or your antivirus)
  before installing; that scan is still pending for this build.
  The portable package is staged by `build_windows_release.bat`
  into `dist\portable\NRGB\`, but running it on the PC is part
  of the same pending hardware test.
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
- **All effects are test-pending.** The AURA catalogue holds Off
  plus 14 named hardware modes and a per-LED direct-frame builder;
  all are implemented and simulation-tested, none is confirmed on
  real hardware. Any that glitches will be removed. There is no
  verified speed byte, so effect speed is not claimed. Music mode
  normally received its audio feed from Armoury Crate — on its own
  it may do nothing; the test will tell.
- **Dimmed multi-colour effects are static.** EC35/EC36 carry no
  brightness byte, so Rainbow / Spectrum Cycle / Wave and the
  other firmware-colour modes can only be dimmed by rendering a
  brightness-scaled direct frame (rainbow gradient; red-pulse as
  static red). Below 100% brightness those effects therefore do
  not animate and speed does not apply; at 100% they are the
  animated firmware modes. This backend applies once and never
  streams, so animated-plus-dimmed is not offered rather than
  faked. Single-colour effects (Static, Breathing, ...) dim at
  any brightness via their scaled EC36 colour and keep animating.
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

- The profile system (selection save/restore, Default profile,
  recovery from the previous valid copy if the file is corrupt) and
  the profile panel (create/rename/delete/import/export/default)
  are implemented and software-tested; applying a profile on real
  hardware is part of the pending visual test.
- Startup and tray behaviour are optional and off by default; the
  installer options for the desktop shortcut and "Start with
  Windows" are also off by default.
- The path for sending a command to an unknown device is closed in
  code — a new device works only once it has a verified record and
  a driver. That is a safety feature, but it also means new
  hardware does not get support immediately.
- Mock devices and the fake controller exist only in unit and
  simulation tests; they are not evidence of hardware
  compatibility. (Test counts change as suites grow — run
  `ctest` for the current number instead of trusting a count
  written in a doc.)
- Settings are saved beside the EXE (`nrgb-settings.json`), which
  is why the install is per-user and the portable folder must be
  writable. Uninstalling deliberately keeps settings, profiles
  and logs; delete the folder by hand for a clean removal.
- No OpenRGB code is included (GPL-2.0; it will not be copied or
  linked without a licensing decision) — so OpenRGB's device list
  is not N/RGB's support list.
- The app is for Windows 10/11; there is no Linux/macOS version
  (the core library is tested there, but the hardware transport is
  Windows-only).

## Phase 3 backends, SDKs and security (2026-12-13)

- 43 modular backends are registered (ASUS, MSI, Gigabyte, ASRock,
  Colorful, Biostar, NZXT and every existing database family), but
  only the verified ASUS AURA `0B05:19AF` controller may receive a
  command, and its colour output is still hardware-UNVERIFIED.
  Colorful and Biostar are UNKNOWN research slots. Every other
  backend is DETECTED ONLY, UNSUPPORTED or COMPATIBLE
  (identification only). A registry/database entry is not support.
  Full table: `docs/BACKENDS-AND-SDK.md`.
- No vendor SDK DLL is bundled for any brand: official SDKs exist
  for some brands, but no redistribution licence was verified, so
  the bundling gate stays closed.
- There is no plugin system and no auto-updater; the security policy
  module refuses unsigned/unpinned DLL loads and unsigned remote
  code if either is ever proposed. DLL search is restricted to the
  app directory and System32.
- Physical hardware verification is still PENDING for every claim
  above; Phase 3 did no PC test and sent no colour command.

## Phase 4 release pass and exact blockers (2026-12-13)

Phase 4 audited the whole project and fixed everything fixable
without a PC/hardware test (see `CHANGELOG.md` [0.14.2]). The
remaining blockers are exact and external; none is hidden behind a
placeholder or a fake feature:

1. **Windows runtime** — this exact v0.14.2 build has not been run
   on Windows yet (cross-compiled with MinGW-w64; MSVC compile and
   a Defender scan are also pending).
2. **Physical RGB** — colour/effect/LED-count/restore/conflict
   behaviour on the real motherboard and fans is UNVERIFIED and
   PENDING with the owner present
   (`verification/HARDWARE-ACCEPTANCE-CHECKLIST.md`). No PC test and
   no colour command were done in Phase 4.
3. **GitHub binary assets** — the repository push carries text
   files; binary assets (icons, installer bitmaps, EXEs) could not
   be pushed through the available connector and remain local /
   in the release packages only.
4. **Qt compile** — the optional Qt 6 UI is implemented but its
   compile is UNVERIFIED here (no Qt in the build environment); the
   shipped Win32 UI does not depend on it.
5. **Inno Setup binary** — `installer/NRGB.iss` is maintained and
   audited, but no Inno compiler is available here, so only the
   NSIS installer binary is built. Ship one installer, not both.
6. **Code signing / SmartScreen** — builds are unsigned; SmartScreen
   may warn about an unknown publisher. Verify `SHA256SUMS.txt`.
7. **SDK licences** — no vendor SDK redistribution licence verified;
   no vendor DLL is bundled and the bundling gate stays closed.
8. **Colorful / Biostar identification** — UNKNOWN research slots;
   no verified controller identification exists yet, so they can
   never receive commands.

Accessibility limits, stated plainly: the custom-drawn Win32 UI has
keyboard shortcuts (Ctrl+1/2/3 pages, F5 Check Again, Ctrl+Q close,
Esc closes pickers) and responsive auto-scaling with per-monitor
DPI, but it has no native tab stops, no screen-reader (MSAA/UIA)
support and no Windows high-contrast theme yet. Those need a
Windows runtime to implement and verify honestly.

## RGB RAM (v1.0.0)

RAM modules are detected and classified, but no RAM lighting
command is sent yet: there is no verified safe SMBus write path and
no physical RAM test. CORSAIR is COMPATIBLE only through the
official iCUE SDK with iCUE running. See
`docs/RAM-COMPATIBILITY-MATRIX.md`.
