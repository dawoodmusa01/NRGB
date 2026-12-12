# N/RGB — Backends, SDK licensing and security (Phase 3)

Last updated: 2026-12-12 · Version 0.13.0 · Owner: Musa01

Copyright © 2026 Dawood Musa. All rights reserved.

**Currently works with ASUS motherboards only. Support for other motherboards is coming soon.**

## What a "backend" is here

Every brand/family has one modular backend descriptor in
`cpp/include/urgb/backend_registry.hpp` (built from the existing
driver-family catalogue, plus the verified controller, the RAM
out-of-scope slot, and the research-only Colorful/Biostar slots).
A backend records, separately: identification (vendor IDs and exact
VID/PID pairs where publicly documented), protocol status, SDK and
licence status, and implementation status as three different claims
— **implemented** / **software-tested** / **hardware-verified**.

## Honest labels — the only words used

| Label | Meaning | Hardware command? |
|---|---|---|
| SUPPORTED | Verified protocol, hardware-verified control | Yes |
| PARTIALLY SUPPORTED | Verified controller, control implemented + simulation-tested, colour output not yet hardware-verified | Yes, that exact controller only |
| DETECTED ONLY | Exact VID/PID identification; protocol not verified here | Never |
| UNSUPPORTED | Known, deliberately not controlled (or out of scope) | Never |
| COMPATIBLE (identification only) | Vendor family can be named; no exact model claimed | Never |
| UNKNOWN | Research scope only; nothing verified | Never |

Being in the database or the registry is **not** support. The command
gate (`BackendDescriptor::maySendHardwareCommand` +
`authorizeBackendCommand`) requires a SUPPORTED/PARTIALLY SUPPORTED
label **and** a hardware-verified protocol **and** the exact verified
controller VID/PID. Today exactly **1 of 43** backends passes: the
ASUS AURA `0B05:19AF` controller. Colour output on it remains
hardware-UNVERIFIED until the visual test with Musa01 present
(`verification/HARDWARE-ACCEPTANCE-CHECKLIST.md`).

## Backend table (generated from the registry, 2026-12-12)

Implemented/software-tested/hardware-verified are shown as
`impl/tested/verified`.

| Brand | Ecosystem | Label | Exact IDs | Protocol | Official SDK | impl/tested/verified | Command? |
|---|---|---|---:|---|---|---|---|
| ASUS | Aura Sync | PARTIALLY SUPPORTED | 1 exact | verified on hardware (probe) | ASUS Aura SDK | yes/yes/no | YES (verified controller only) |
| ASUS | Aura Sync | DETECTED ONLY | 6 exact | identification only, no protocol | ASUS Aura SDK | yes/yes/no | no |
| ASUS | Aura Sync | DETECTED ONLY | 29 exact | identification only, no protocol | ASUS Aura SDK | yes/yes/no | no |
| MSI | Mystic Light | DETECTED ONLY | 44 exact | identification only, no protocol | MSI Mystic Light / MSI Center SDK | yes/yes/no | no |
| Gigabyte | RGB Fusion 2.0 | DETECTED ONLY | 4 exact | identification only, no protocol | Gigabyte RGB Fusion SDK | yes/yes/no | no |
| ASRock | Polychrome Sync | DETECTED ONLY | 2 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Razer | Chroma | DETECTED ONLY | 25 exact | identification only, no protocol | Razer Chroma SDK | yes/yes/no | no |
| Corsair | iCUE | DETECTED ONLY | 65 exact | identification only, no protocol | Corsair iCUE SDK | yes/yes/no | no |
| Logitech | G HUB / Lightsync | DETECTED ONLY | 42 exact | identification only, no protocol | Logitech LED SDK | yes/yes/no | no |
| SteelSeries | GG / PrismSync | DETECTED ONLY | 45 exact | identification only, no protocol | SteelSeries GameSense SDK | yes/yes/no | no |
| HyperX | NGENUITY | DETECTED ONLY | 28 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Cooler Master | MasterPlus+ | DETECTED ONLY | 1 exact | identification only, no protocol | Cooler Master SDK | yes/yes/no | no |
| NZXT | CAM | DETECTED ONLY | 12 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Lian Li | L-Connect | DETECTED ONLY | 7 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Thermaltake | TT RGB PLUS | COMPATIBLE (identification only) | 0 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Glorious | Glorious Core | DETECTED ONLY | 1 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Bloody | KeyDominator | DETECTED ONLY | 6 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Hyte | Nexus Link | DETECTED ONLY | 2 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Elgato | Stream Deck | UNSUPPORTED | 4 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Holtek OEM | vendor software (model dependent) | COMPATIBLE (identification only) | 0 exact | identification only, no protocol | none verified | yes/yes/no | no |
| AOC | AOC G-Menu | DETECTED ONLY | 4 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Alienware | Alienware Command Center | DETECTED ONLY | 6 exact | identification only, no protocol | Alienware LightFX SDK | yes/yes/no | no |
| Obinslab | ObinsKit | DETECTED ONLY | 5 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Arctic | vendor software | DETECTED ONLY | 1 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Areson OEM | vendor software (model dependent) | DETECTED ONLY | 6 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Cougar | Cougar UIX | DETECTED ONLY | 2 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Creative | Sound Blaster Command | DETECTED ONLY | 1 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Cryorig | vendor software | DETECTED ONLY | 1 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Airgoo | vendor software | DETECTED ONLY | 9 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Instant OEM | vendor software (model dependent) | DETECTED ONLY | 3 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Intel | Intel Arc Control | DETECTED ONLY | 1 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Clevo | vendor software | DETECTED ONLY | 2 exact | identification only, no protocol | none verified | yes/yes/no | no |
| JGINYUE | vendor software | DETECTED ONLY | 2 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Keychron | Keychron Launcher / VIA | DETECTED ONLY | 42 exact | identification only, no protocol | none verified | yes/yes/no | no |
| LG | LG OnScreen Control | DETECTED ONLY | 1 exact | identification only, no protocol | none verified | yes/yes/no | no |
| LEGO | none | UNSUPPORTED | 1 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Lenovo | Lenovo Vantage | DETECTED ONLY | 7 exact | identification only, no protocol | none verified | yes/yes/no | no |
| MNT | open firmware | DETECTED ONLY | 2 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Sinowealth OEM | vendor software (model dependent) | DETECTED ONLY | 2 exact | identification only, no protocol | none verified | yes/yes/no | no |
| Sony | PlayStation Accessories | UNSUPPORTED | 5 exact | identification only, no protocol | none verified | yes/yes/no | no |
| RAM (all brands) | SMBus (closed) | UNSUPPORTED | 0 exact | identification only, no protocol | none verified | no/yes/no | no |
| Colorful | iGame Center / RGB | UNKNOWN | 0 exact | unknown | none verified | no/no/no | no |
| Biostar | Vivid LED DJ / RGB Sync | UNKNOWN | 0 exact | unknown | none verified | no/no/no | no |

Totals: 43 backends — 0 SUPPORTED, 1 PARTIALLY SUPPORTED,
34 DETECTED ONLY, 4 UNSUPPORTED (incl. RAM out of scope),
2 COMPATIBLE (identification only), 2 UNKNOWN (Colorful, Biostar).
RAM brands in the identification database (G.Skill, Corsair,
Kingston, Crucial, TeamGroup, XPG/ADATA, Patriot, PNY, Galax,
Colorful, Klevv, Lexar, Zadak) are identification records only:
RAM is out of scope, never shown in the UI, never probed, and no
SMBus command exists.

## SDK licensing check (2026-12-12)

Question asked for every brand: does an official developer SDK
exist, and does its licence allow redistributing (bundling) its DLL
with N/RGB?

Result: official SDKs are publicly documented for ASUS (Aura SDK),
Razer (Chroma SDK), SteelSeries (GameSense SDK), Corsair (iCUE
SDK), Logitech (LED SDK), MSI (Mystic Light / MSI Center SDK),
Gigabyte (RGB Fusion SDK), Cooler Master and Alienware (LightFX).
For **none** of them was redistribution verified from licence text
in this check, and for the remaining brands no official SDK was
verified at all. Therefore **no vendor SDK DLL is bundled**, and the
code gate `sdkMayBeBundled()` refuses bundling until a licence has
actually been read and redistribution verified. N/RGB's control
path is its own clean-room driver; no OpenRGB or vendor code,
protocol bytes or packet layouts were copied.

## 5V ARGB vs 12V RGB

These are different electrical interfaces and are kept apart by the
type system (`cpp/include/urgb/lighting_interface.hpp`):
**5V ARGB (3-pin, addressable)** vs **12V RGB (4-pin, analog)**.
UI labels always carry the voltage. `validateHeaderCommand()`
refuses a mismatch and refuses an unknown voltage on either side;
there is no conversion between the two. The existing safety-layer
voltage validation remains in force underneath.

## Security

- **DLL sideloading:** the process calls
  `SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_APPLICATION_DIR |
  LOAD_LIBRARY_SEARCH_SYSTEM32)` at startup, and the one runtime
  load (`comdlg32.dll` for file dialogs) uses
  `LoadLibraryExA(..., LOAD_LIBRARY_SEARCH_SYSTEM32)`. A DLL planted
  beside the EXE, in the working directory or on PATH is never
  loaded as a system DLL.
- **Plugin/DLL policy** (`cpp/include/urgb/security.hpp`): any
  future library load must be an absolute `.dll` path inside the
  install directory or System32, with a verified signature or a
  pinned SHA-256; plugins need install-dir + signature + hash.
  Relative names, UNC paths, temp/download folders are refused.
- **Updates:** N/RGB is fully offline and has no updater. The policy
  gate for any future updater requires a user-initiated HTTPS
  download with a verified signature **and** a matching SHA-256.
  Unsigned remote code and silent updates are refused.
- **Path traversal / input validation:** profile/settings file names
  reject `..`, separators, NTFS alternate data streams, reserved
  device names and trailing dots/spaces; path containment is checked
  after normalisation; bounded-text validation rejects control
  characters and overlong input. SHA-256 is implemented in-tree
  (FIPS 180-4) so hash pinning needs no third-party crypto.

## Conflict / safety (unchanged rules, wider catalogue)

The vendor-conflict catalogue now covers every backend brand
(23 RGB apps + MSI Afterburner/RTSS as non-RGB companions).
Running vendor software alone is still not a conflict; unknown
ownership means no write; safe mode is per-device; there is no
auto-resume after a conflict clears; vendor apps are never
terminated, disabled or uninstalled; a motherboard-controller
transport/protocol fault halts motherboard writes with no retry.

## Performance (measured, Linux VM simulation)

Registry build (43 backends) about 0.14 ms once at first use;
find+identify about 0.34 µs per pair; command authorisation about
7 ns; backend status page build about 0.04 ms. Phase 2 numbers did
not regress (see `docs/BENCHMARK-REPORT.md`, Phase 3 addendum).
Windows/hardware numbers remain UNVERIFIED.

## RGB RAM backends (v0.13.0)

Modular per-brand RAM backends with SMBIOS detection. The CORSAIR
iCUE SDK is not bundled (redistribution licence not verified) and
requires iCUE running. No SMBus register write is implemented.
See `docs/RAM-COMPATIBILITY-MATRIX.md`.
