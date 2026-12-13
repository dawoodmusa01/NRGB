# N/RGB — Ecosystem Sync Report (v0.14.1)

Last updated: 2026-12-13 · Version 0.14.1 · Owner: Musa01

Copyright (C) 2026 Dawood Musa. Licensed under the terms in `LICENSE`.

## Summary

v0.14.1 adds an ecosystem layer at the **software level**: a core
`ecosystem` module that coordinates sync groups, effects, the effect
designer model, profiles and conflict handling in one place, instead
of each feature deciding on its own which devices a lighting change
applies to.

That sentence needs its limit stated in the same breath: **software
sync is not hardware sync.** The ecosystem layer can plan, group,
preview and schedule a look across everything it knows about, but a
command is only ever sent to hardware that is eligible to receive
one. Today that is exactly one controller — the identity-verified
ASUS AURA controller (`0B05:19AF`). Everything else is planned,
previewed or disclosed, never commanded.

**Currently works with ASUS motherboards only. Support for other
motherboards is coming soon.**

No PC hardware test was done for this release, and physical testing
is still pending with Musa01 present. Nothing in this report is a
claim that a colour, effect or sync look has been seen working on
real hardware.

## What "implemented" means here

Three claims are kept separate, as everywhere in this project:

- **Implemented** — the code exists in the core module.
- **Software-tested** — unit / mock / fake-controller simulation
  tests exercise the software behaviour. Simulation is never
  evidence of hardware compatibility.
- **Hardware-verified** — proven on the real device, visually
  confirmed, dated in `docs/HARDWARE-MATRIX.md`.

For v0.14.1, sync, effects, the designer, profiles and conflict
handling are implemented at the software level. None of the new
ecosystem behaviour is hardware-verified, because no PC test was
done for this build.

## Sync model

- Devices and channels can be grouped so one look (effect, colours,
  brightness, speed, direction) is planned for the whole group at
  once, with per-channel eligibility decided centrally.
- A channel enters a sync plan only if it is actually detected,
  selected by the user, and eligible to receive commands. Deselected,
  undetected, DETECTED ONLY, UNSUPPORTED, UNKNOWN and conflicted
  channels are skipped, each with a stated reason — skips are
  disclosed, not hidden.
- Hardware sync therefore reaches only the verified ASUS AURA
  controller's channels (motherboard onboard RGB and its detected
  ARGB headers). Even there, colour/effect output remains
  hardware-unverified until the pending physical test passes; the
  probe (firmware and config table) is what was verified earlier,
  not the light output.
- For every other device in a group, the sync result is an
  **approximation / disclosure**: the UI can show what the look
  would be and why that device is not receiving it. An approximate
  preview must never be presented as the device actually lighting
  up, and a group containing ineligible devices must say so plainly
  rather than reporting full sync.

## Effects and designer

- The effects catalogue and frame generation are software-level:
  effect descriptors, colour sequences, zones, phase offsets and
  custom keyframes are computed in the core and handed to the
  existing verified send path. Where a device-side (hardware)
  effect exists it is preferred, to keep CPU use low and avoid
  streaming; software frames are for cases that need per-LED
  control.
- The designer is a model for building a custom look (keyframes,
  zones, timing) and previewing it. A preview is an approximation
  of what eligible hardware would show; it is not a measurement of
  any real LED, and for ineligible devices it changes nothing on
  the device itself.
- No effect is claimed hardware-verified. Any effect that glitches
  in the pending physical test will be removed or fixed before it
  is claimed.

## Profiles

- Profiles store the ecosystem look (sync groups, effect/designer
  settings, selection) alongside the existing profile data, with the
  same strict validation as before: invalid values are rejected,
  not silently clamped, and corrupt files fall back to the previous
  valid copy where one exists.
- Applying a profile follows the same order as before — detect,
  load and validate, restore selection, check ownership, then apply
  — and the apply step still only reaches eligible channels.
  Restoring a profile can never make an ineligible device eligible:
  RAM, DETECTED ONLY, UNSUPPORTED and UNKNOWN devices do not open
  via a profile or via Select All.
- Applying a profile on real hardware is part of the pending
  physical test; profile save/load behaviour itself is
  software-level.

## Conflict handling

- Conflict handling is device-scoped: a verified conflict or
  unknown ownership puts only that device into safe mode / read-only
  while the rest of the ecosystem keeps working. A vendor app merely
  running is not, by itself, a conflict.
- N/RGB never closes, disables or uninstalls a vendor RGB app
  (Armoury Crate / Aura Sync, iCUE, MSI Center, Synapse, G.SKILL
  Trident Z Lighting Control, etc.), and never force-acquires
  ownership. Simultaneous control with a vendor app is never
  promised.
- There is no automatic resume after a conflict: the device stays
  deselected until the user selects it again explicitly, after
  ownership is verified free.
- Companion apps that do not control RGB (for example MSI
  Afterburner / RTSS) are not treated as conflicts and are never
  interfered with.

## RAM in the ecosystem

RAM status is unchanged in kind and stated exactly:

| Brand | Status |
|---|---|
| CORSAIR | COMPATIBLE — only through the official iCUE SDK path, which requires iCUE running and owning the modules; the SDK is not bundled |
| G.SKILL, Kingston, ADATA, TEAMGROUP, GeIL, Patriot | DETECTED ONLY — identified, no safe control path yet |
| Crucial, KLEVV | UNSUPPORTED — no verified control path established |
| Other / unknown modules | UNSUPPORTED — never declared compatible on a guess |

- **No RAM brand or module is VERIFIED.** No physical RAM test has
  been done.
- There is **no unsafe SMBus access** in this build: no SMBus/I2C
  register write, no PawnIO, no admin service. Detection reads
  SMBIOS memory-device records only.
- RAM therefore takes part in ecosystem planning and disclosure
  only. A sync group containing RAM must disclose that the RAM is
  not being lit by N/RGB (for CORSAIR, lighting remains iCUE's,
  under iCUE's control), instead of implying full-ecosystem sync.

## Motherboards and other devices

- Motherboard control: **ASUS only**; support for other
  motherboards is coming soon. Other brands in the database are
  identification only and never receive commands. Identification
  is not support, and brand support is not model support.
- Peripherals and other categories (mouse, keyboard, GPU, AIO, fan
  controllers, headsets, etc.) keep their existing honest statuses
  in `docs/HARDWARE-MATRIX.md`; the ecosystem layer does not upgrade
  any of them. In particular the Glorious Model O mouse remains
  DETECTED ONLY (config read verified, colour write not
  implemented) and the Bloody MS68 keyboard remains UNSUPPORTED.

## What is still pending

1. Physical test with Musa01 present: colour/effect/sync output on
   the real ASUS controller and headers, profile apply, deselect
   restore, and conflict behaviour — visually confirmed and dated
   before any hardware-verified claim is made.
2. CORSAIR/iCUE physical test, if and when Musa01 approves it; until
   then CORSAIR stays COMPATIBLE (iCUE-dependent), not VERIFIED.
3. Any non-ASUS motherboard support: coming soon means not in this
   release, with no date promised here.
4. Benchmark numbers for this release are reported separately by
   the parent task; this report deliberately contains none, so no
   performance figure is claimed or implied here.

## Bottom line

v0.14.1 makes the software think like one ecosystem — sync groups,
effects, designer, profiles and conflict handling coordinated in
the core `ecosystem` module. The hardware truth is narrower and is
stated plainly: ASUS motherboards only, one eligible controller,
RAM not lit by N/RGB, no VERIFIED RAM, no unsafe SMBus, and
physical testing still pending.
