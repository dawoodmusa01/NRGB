# N/RGB — Official vendor SDK / interface research (v1.0.0)

Last updated: 2026-12-13 · Version 1.0.0 · Owner: Musa01
Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.

Merged 2026-12-13 from the supplied
`NRGB-Electron-Project-0.14.3-with-editable-backend-source-0.15.0.zip`
(`backend-src/docs/vendor-sdk-research.md`, research checked
2026-12-13) and reconciled with this project's existing
`docs/ASUS-SDK-LICENSING.md` and `docs/BACKENDS-AND-SDK.md`.

This is documentation discovery only. It is **not** a claim that any
vendor SDK is installed, bundled, licensed for redistribution, or
hardware-tested, and it promotes no vendor to a new support level.
Current support truth is unchanged: **ASUS motherboards only**
(verified ASUS AURA USB HID controller 0B05:19AF, partially
supported), everything else detected-only / unsupported / unknown
exactly as `docs/ADAPTER-STATUS.md` states. Physical colour output
is **UNVERIFIED** until the owner's Apply test on real hardware.

## ASUS Aura

- Official Aura Ready REST API:
  `https://www.asus.com/microsite/aurareadygamesdk/game_sdk_restful.html`
- Local service endpoint documented by ASUS:
  `http://127.0.0.1:27339/AuraSDK`.
- Documented device types include `Motherboard` and
  `Motherboard_LED_Strip`; the API requires explicit SDK control
  acquisition and has a release call that restores default effects.
- The SDK API supports set-colour operations. A safe integration
  must first identify the installed service/version and resolve
  process/ownership conflicts. It must not silently acquire
  ownership. The documented device categories do not establish
  independently addressable physical ARGB header pins on every
  board.
- ASUS Aura SDK v3.1 documentation:
  `https://www.asus.com/microsite/aurareadydevportal/index.html`.

**Licence / service caveat (binding for N/RGB):** both ASUS paths
are service-based, not a standalone redistributable library. Aura
SDK v3.1 is a COM API delivered as part of ASUS Lighting Service
with per-device HAL packages (in practice the Armoury Crate / Aura
stack installed and running); the REST API likewise talks to that
installed local service. No official ASUS page found grants a
licence to copy or redistribute Aura SDK binaries with a
third-party application. Therefore **no ASUS SDK DLL, COM
component, service or HAL package is bundled with N/RGB, and N/RGB
does not depend on the ASUS Aura SDK at runtime** (full analysis:
`docs/ASUS-SDK-LICENSING.md`; the `sdkMayBeBundled()` gate in
`cpp/src/backend_registry.cpp` stays closed). The supported ASUS
path remains N/RGB's own clean-room verified HID protocol
implementation (`cpp/src/aura_driver.cpp`,
`cpp/src/hid_transport_win.cpp`): standard user, no vendor DLL, no
service, no kernel driver. A future optional Aura-service adapter
would need, first: licence terms read and redistribution/use
verified, the exact installed service/version identified, explicit
(non-silent) ownership acquisition with a release path, and
owner-present physical verification. Until then it does not exist
in this codebase and must not be described as support.

## MSI Mystic Light

- Official SDK landing page:
  `https://www.msi.com/Landing/mystic-light-rgb-gaming-pc/download`.
- MSI describes a developer SDK for motherboard and peripheral LED
  control, for Visual Studio C++/C#.
- The published developer guide states Mystic Light-related
  applications must be installed before SDK functions are used.
  This is therefore an optional vendor-service integration, not a
  self-contained low-level controller implementation.
- N/RGB status: **DETECTED ONLY**. The SDK is not bundled (no
  redistribution licence verified) and no MSI command is sent.

## Gigabyte RGB Fusion

- Official SDK page: `https://www.gigabyte.com/us/mb/rgb/sdk`.
- Gigabyte publishes an SDK intended to let third-party software
  control RGB Fusion motherboard lighting. The package/API and
  model coverage must be obtained and verified before
  implementation.
- N/RGB status: **DETECTED ONLY**. The SDK is not bundled and no
  Gigabyte command is sent.

## ASRock Polychrome

- Official support material documents the Polychrome RGB utility
  and effects, but no public third-party developer SDK/API was
  located in this research pass.
- Official support FAQ: `https://www.asrock.com/support/faq.asp?k=polychrome`.
- Official software guide:
  `https://download.asrock.com/Manual/Software/AMD%20X870/Software_BIOS%20Setup%20Guide_English.pdf`.
- Do not reverse-engineer or write undocumented controller
  registers as a substitute for a supported interface.
- N/RGB status: **DETECTED ONLY**; no ASRock command is sent.

## Colorful iGame

- Official iGame Center page describes motherboard and
  graphics-card lighting control:
  `https://www.colorful.cn/iGame/index.html`.
- No public third-party SDK/API contract was located. Treat its
  control path as proprietary until Colorful supplies an interface
  specification or SDK.
- N/RGB status: **UNKNOWN** identification/control (the board
  vendor can be named from firmware strings; that naming grants no
  control). No Colorful command is sent.

## RAM vendors

No RAM vendor write adapter is included. Do not use raw SMBus/I2C
writes, PawnIO, undocumented SPD paths, or a privileged helper
service without an explicitly approved, documented interface and
exact module validation. Corsair remains **COMPATIBLE only through
the official iCUE SDK** with iCUE installed/running/owning the
modules; the SDK is not bundled, the physical test is pending, and
N/RGB sends no RAM command today. G.SKILL, Kingston, ADATA,
TEAMGROUP, GeIL and Patriot are **DETECTED ONLY**; Crucial and
KLEVV are **UNSUPPORTED**. See `docs/RAM-COMPATIBILITY-MATRIX.md`.
