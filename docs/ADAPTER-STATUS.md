# N/RGB — Vendor adapter status (v1.1.0)

Last updated: 2026-12-13 · Version 1.1.0 · Owner: Musa01
Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.

Merged 2026-12-13 from the supplied 0.14.3/0.15.0-src zip's
`backend-src/ADAPTER-STATUS.md`, corrected to this project's real
backend truth. That zip's table described its own no-write source
stub, in which even ASUS was detected-only; the real N/RGB backend
in this tree (`cpp/`) does have the verified ASUS HID path, so the
ASUS row below is **partially supported**, not detected-only. No
other row was promoted: detection/naming never enables a write.

| Vendor | Adapter slot | Current status | Write path |
|---|---|---|---|
| ASUS Aura | Verified HID adapter (`cpp/src/aura_driver.cpp`) | VERIFIED — only the exact ASUS AURA LED controller (USB HID 0B05:19AF, static/breathing verified); other ASUS controllers and PRIME X570 profiles (COMPATIBLE) receive no command | Own clean-room HID protocol, through the safety/ownership gate; physical colour UNVERIFIED until owner Apply test. No ASUS SDK bundled (service/licence caveat: `docs/VENDOR-SDK-RESEARCH.md`, `docs/ASUS-SDK-LICENSING.md`) |
| MSI Mystic Light | Separate adapter slot | DETECTED ONLY | None — SDK is vendor-service-dependent, not bundled, no command sent |
| Gigabyte RGB Fusion | Separate adapter slot | DETECTED ONLY | None — SDK package/API/coverage not obtained or verified, not bundled, no command sent |
| ASRock Polychrome | Separate adapter slot | DETECTED ONLY | None — no public SDK/API located; no undocumented register writes |
| Colorful iGame | Separate adapter slot | NOT VERIFIED (no verified identification/control path) | None — proprietary until Colorful supplies an interface |
| Corsair (RAM) | Separate RAM adapter slot | COMPATIBLE only through official iCUE SDK (iCUE installed, running, owning modules) | None today — SDK not bundled, physical test pending, no RAM command sent |
| G.SKILL, Kingston, ADATA, TEAMGROUP, GeIL, Patriot (RAM) | Separate RAM adapter slots | DETECTED ONLY | None — no SMBus/I2C writes |
| Crucial, KLEVV (RAM) | Separate RAM adapter slots | UNSUPPORTED | None |
| 12V RGB headers | Motherboard probe count only | DETECTED ONLY (grey in UI) | None — no verified 12V write |

Rules that keep this table honest:

- A row moves up only with a documented interface, exact hardware
  IDs/firmware constraints, protocol-level tests, and
  owner-present physical verification. Detection alone never
  enables writes.
- No vendor SDK is bundled without a verified redistribution
  licence; the `sdkMayBeBundled()` gate stays closed.
- No undocumented register, SMBus/I2C, PawnIO or kernel-driver
  write path exists in this codebase.
- Backend protocol 1.0 reports this same truth in-band:
  `getCapabilities` returns the vendor/RAM rows above plus
  `safety.ramWrite=false`, `safety.smbusWrite=false`,
  `safety.vendorSdkBundled=false`.


## v1.1.0 universal engine

Independent adapters (detection != controllability), automatic
protocol selection (verified USB HID > verified SMBus > licensed
SDK > detection only; no blind SMBus writes), safety manager
(unknown = READ-ONLY / SAFE MODE, vendor apps never terminated,
simultaneous writes prevented, rollback where verified), PRIME
X570 family profiles COMPATIBLE, GPU detection DETECTED ONLY
(EVGA GeForce GTX 960 included), roadmap P1-P10 in
`docs/UNIVERSAL-ROADMAP.md`. Statuses are exactly VERIFIED /
COMPATIBLE / DETECTED ONLY / UNSUPPORTED / NOT VERIFIED.
