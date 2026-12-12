# N/RGB v0.14.0 — Ecosystem sync (software level)

Last updated: 2026-12-13 · Version 0.14.0 · Owner: Musa01

Copyright (C) 2026 Dawood Musa. Licensed under the terms in `LICENSE`.

## What's new

- **Ecosystem core module.** Sync groups, effects, the effect
  designer model, profiles and conflict handling are now coordinated
  in one core `ecosystem` module at the software level, so every
  feature decides channel eligibility the same way instead of each
  deciding on its own.
- **Sync groups.** One look (effect, colours, brightness, speed,
  direction) can be planned for a group of channels at once. Only
  detected, selected and eligible channels are planned; every skip
  is disclosed with its reason instead of a blanket success message.
- **Effects and designer.** Custom looks (keyframes, zones, timing)
  are built and previewed in software and sent through the existing
  safety-gated apply path. Previews are approximations and are
  labelled as such.
- **Profiles carry the ecosystem look.** Sync groups and designer
  settings save and restore with the profile, under the same strict
  validation as before (invalid values rejected, not clamped;
  corrupt files recover from the previous valid copy where one
  exists).
- **Conflict handling stays device-scoped.** A verified conflict or
  unknown ownership puts only that device into safe mode while the
  rest keep working; there is no automatic resume, and vendor apps
  are never closed, disabled or uninstalled.

## The hardware truth, unchanged

- **Currently works with ASUS motherboards only. Support for other
  motherboards is coming soon.** Other brands in the database are
  identification only and never receive commands.
- Hardware sync reaches only the identity-verified ASUS AURA
  controller (`0B05:19AF`) and its detected channels. For every
  other device, sync is planning, preview approximation and
  disclosure — not light output. Even on the ASUS controller,
  colour/effect output is not hardware-verified yet.
- **No PC test was done for this release, and physical testing is
  still pending** with Musa01 present. Nothing in this release is
  claimed to have been seen working on real hardware.

## RGB RAM status, stated exactly

- CORSAIR: **COMPATIBLE**, only through the official iCUE SDK path,
  which requires iCUE running and owning the modules. The SDK is
  not bundled.
- G.SKILL, Kingston, ADATA, TEAMGROUP, GeIL, Patriot:
  **DETECTED ONLY** — identified, no safe control path yet.
- Crucial, KLEVV: **UNSUPPORTED** — no verified control path
  established. Unknown modules are never declared compatible.
- **No RAM brand or module is VERIFIED.** No physical RAM test has
  been done.
- There is **no unsafe SMBus access** in this build: no SMBus/I2C
  register write, no PawnIO, no admin service. Detection reads
  SMBIOS memory-device records only, and every physical RAM apply
  is refused with a clear reason. A sync group or profile containing
  RAM discloses that N/RGB is not lighting the RAM.

## Safety

- Only the verified ASUS AURA controller may receive commands, after
  identity, ownership and payload validation. Unknown ownership
  means no write. A motherboard-controller fault halts motherboard
  writes with no automatic retry; ownership failures stay
  device-scoped.
- Deselecting cancels pending writes and restores previous/default
  lighting where supported (with a warning where it is not); it
  never turns RGB off as a side effect. Select All, sync groups and
  profiles cannot open a channel that direct selection cannot.
- N/RGB remains an offline, per-user Windows app: no account, no
  telemetry, no network features, no auto-update, no plugins, no
  administrator rights, no installed driver or service, and no
  bundled vendor SDK DLL.
- Builds are unsigned; SmartScreen may warn about an unknown
  publisher. Scan the installer with Windows Defender (or your
  antivirus) before installing, and verify `SHA256SUMS.txt`.

## Known limitations

- Physical verification of colour/effect/sync output, profile apply,
  deselect restore and conflict behaviour on real hardware is
  pending; treat applying a look as an experiment until the visual
  test passes.
- The designer/sync preview is an approximation, not a measurement
  of any real LED.
- Accessibility limits remain: keyboard shortcuts exist, but there
  are no native tab stops, no screen-reader (MSAA/UIA) support and
  no Windows high-contrast theme yet.
- Benchmark figures for this release are reported separately; these
  notes deliberately contain none, so no performance claim is made
  or implied here.

## More detail

- `docs/ECOSYSTEM-SYNC-REPORT.md` — sync model and its limits
- `docs/UI-UX-REPORT-v0.14.0.md` — interface behaviour and
  truthfulness rules
- `docs/SECURITY-REGRESSION-v0.14.0.md` — safety gates and
  regression checks
- `docs/HARDWARE-MATRIX.md` and `docs/RAM-COMPATIBILITY-MATRIX.md` —
  per-device and per-brand status
- `docs/KNOWN-LIMITATIONS.md` — everything not done or not verified
