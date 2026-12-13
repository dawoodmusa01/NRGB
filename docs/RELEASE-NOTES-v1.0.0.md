# N/RGB v1.0.0 — release notes

Owner: Musa01. Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.
Final packaged build, 2026-12-13. Design unchanged.

## What this release is

The v0.14.2 software (settings/profiles/custom-apply/vendors/12V/
RAM-brand work, explicit controllable capability, confirmation
rules) finalized as **v1.0.0**, merged with the useful parts of the
supplied 0.14.3/0.15.0-src zip and completed with a fuller backend
protocol and a reproducible editable backend source package.

- **Version synchronized to 1.0.0** everywhere current: VERSION
  file, Electron package + lockfile root, Electron fallback/About
  version, backend version + Windows resource files, installer
  scripts, current docs. Historical release notes/reports and
  changelog entries keep their original versions.
- **Backend protocol 1.0**: existing `ping` / `detect` / `apply` /
  `restore` / `custom-apply` / profile operations unchanged, plus
  new read-only `getCapabilities`, `getDevices`, `getEffects`,
  `getStatus`, `getConflicts` and `releaseOwnership` (drops local
  selection/ownership only — sends no lighting command, never
  clears a halt or safe mode). `ping`/`detect` now report
  `version`, `protocolVersion` and the operations list.
  `getCapabilities` states the safety contract in-band
  (`ramWrite=false`, `smbusWrite=false`,
  `vendorSdkBundled=false`).
- **Vendor SDK research merged**: `docs/VENDOR-SDK-RESEARCH.md`
  (official ASUS/MSI/Gigabyte/ASRock/Colorful links from the
  supplied zip, reconciled with `docs/ASUS-SDK-LICENSING.md`),
  `docs/ADAPTER-STATUS.md` (honest adapter table corrected to the
  real backend), and `docs/SDK-ALTERNATIVE.md` (plain-language:
  why no ASUS SDK licence is not a blocker — own clean-room driver,
  like OpenRGB/SignalRGB do with their own drivers/plugins; their
  code is not copied).
- **Editable backend source ships with the project**: the real C++
  backend source (CMake, tests, docs, data) is packaged so
  `nrgb-backend.exe` can be rebuilt from the zip
  (`build-windows.ps1` / `BUILD-WINDOWS.txt`). The supplied zip's
  265-line no-write stub backend was **not** adopted — replacing
  the real backend with it would have been a regression (its
  apply/restore always fail by design); only its research docs
  were merged.
- **Windows build scripts**: `build-windows.ps1` (backend +
  CTest + optional Electron installer) and the Electron project's
  `build-windows.ps1` (NSIS installer + portable on Windows).

## Honest status (unchanged truth)

- **ASUS motherboards only for now** — verified ASUS AURA USB HID
  controller 0B05:19AF, PARTIALLY SUPPORTED. Support for other
  motherboards is coming soon: MSI/Gigabyte/ASRock DETECTED ONLY,
  Colorful UNKNOWN, 12V headers DETECTED ONLY (grey).
- RAM detected per DIMM: Corsair COMPATIBLE only via the official
  iCUE SDK (not bundled, iCUE required, no command sent today),
  G.SKILL/Kingston/ADATA/TEAMGROUP/GeIL/Patriot DETECTED ONLY,
  Crucial/KLEVV UNSUPPORTED, nothing VERIFIED. No SMBus/I2C write
  exists. No vendor SDK is bundled; no undocumented register
  writes; vendor apps are never closed.
- **Physical colour UNVERIFIED**: no colour command was sent to
  any PC for this build and no hardware test was done. The owner
  Apply test on the real motherboard/fans is still pending, as
  are the real-Windows run, MSVC compile, Defender scan and code
  signing (builds are unsigned; SmartScreen may warn).
- Installer: the NSIS installer could not be built in the Linux
  build environment (electron-builder's NSIS target needs wine32,
  which is not installed); the Windows portable build and full
  source are included, plus `build-windows.ps1` to build the
  installer on Windows.
