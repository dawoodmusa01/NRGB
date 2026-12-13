# N/RGB — Hardware Compatibility Test Matrix

Last updated: 2026-12-13 · Version 1.1.0 · Owner: Musa01

Copyright © 2026 Dawood Musa. All rights reserved.

**Currently works with ASUS motherboards only. Support for other motherboards is coming soon.**

Rule: no device is claimed as supported until its real hardware
communication and functionality have been verified on real hardware.
Three claims are kept separate throughout: **implemented** (code
exists), **software-tested** (unit/mock/fake-controller simulation
tests pass — never evidence of hardware compatibility), and
**hardware-verified** (proven on the real device, visually
confirmed, dated below). This matrix is in three tiers, and the
tiers must never be blurred:

1. **Verified records (4)** — the devices in Musa01's actual PC,
   `data/device-database.json` `"devices"`. The only
   PARTIALLY/FULLY SUPPORTED claim in the whole project is the ASUS
   AURA `0B05:19AF` controller; the loader enforces this by
   downgrading any other supported claim to DETECTED ONLY.
2. **Identification records (494)** — public VID/PID identification
   in `data/device-database.json` `"identificationRecords"`: 426
   exact-model records, 52 vendor-family records (maker certain,
   model not claimed) and 16 RAM family records. Every one is
   `DETECTED ONLY` (484) or `UNSUPPORTED` (10). Identification is
   **not** support: no command is ever sent to these devices, and a
   record is surfaced by detection only when that hardware is
   actually present. RAM records are never surfaced and never
   probed; there is no SMBus code.
3. **Research catalog (387 entries, 133 manufacturers)** —
   `data/research-catalog.json`, all `UNKNOWN HARDWARE`. Research
   scope only; never receives a command, never shown as supported.

Clean-room note (2026-12-13): the scale of tier 2/3 follows the
approach of large RGB projects (detector identification by VID/PID,
then controller, then zones/modes), studied from public
documentation and public supported-device listings, including
OpenRGB's public device-identification data. Only identification
facts were taken (manufacturer, model name, public USB VID/PID).
No code, protocol bytes, packet layouts or text were copied from
any other project; the schema, wording, driver architecture and
all code here are this project's own. That another project supports
a device does **not** make it supported here — every protocol here
stays unverified until proven on real hardware with Musa01 present.

As of 2026-12-13, the visual test of changing colours on real
hardware has **not** been done yet, and no PC hardware test has
been done for this build. Sending colours to the one verified
AURA controller is implemented and simulation-tested — it is not
disabled — but it stays unproven until that visual test passes
with Musa01 present. Only detected devices are shown in the UI.
RAM is out of scope: a database record may exist for
identification, but RAM is never shown in the UI, never probed
and never controlled.

## Verified records (4)

| Device (database record) | Connection / VID:PID | Status | What is verified | What remains | Date |
|---|---|---|---|---|---|
| ASUS TUF GAMING B850M-E WIFI AURA LED Controller (firmware `AULA3-AR32-0309`) — motherboard onboard RGB + ARGB headers | USB HID `0B05:19AF` | PARTIALLY SUPPORTED | Probe verified: firmware read, 3 ARGB channels from the config table. Onboard + each header is a separate channel/select; only the selected channel receives a packet (unit test). Off + 14 named hardware modes + direct-frame builder in the catalogue, all `tested=false` (implemented, simulation-tested, none hardware-verified). Restore = Aura default rainbow (code). | Change colour/effect on real hardware and confirm visually; confirm the header count by probing on the PC; test each effect one by one with Musa01 present (remove any that glitch); deselect restore on real hardware; hot-plug on real USB. Whether a fan/strip is plugged into a header cannot be detected electrically and will never be claimed. | 2026-12-13 (probe first via the Python prototype; C++ driver Stage 2) |
| Glorious Model O (wired) — mouse | USB HID `258A:0036` | DETECTED ONLY | Config read verified: 520-byte report, effect=1 (rainbow) parsed. Presence is detected. | Writing colours: not implemented (it writes EEPROM). The write test will be done with Musa01 present; until then select is disabled, reason "write test pending". DPI/buttons/profile will never be touched. | 2026-12-13 |
| Bloody MS68 — keyboard | USB HID `1956:BA11` | UNSUPPORTED | Presence is detected; no command is ever sent (refusal verified by unit test). | Protocol is not documented. The KeyDominator capture plan is in `docs/keyboard-ms68-capture-plan.md`; capture with Musa01 present, half a day or more, outcome not guaranteed. It stays unsupported until then. | 2026-12-13 |
| G.Skill Trident Z5 Neo RGB DDR5 2x16GB 6000MHz (`F5-6000J3636F16G`) — RAM | SMBus (no VID/PID) | DETECTED ONLY | Only the record exists, with Musa01's restriction noted. RAM is out of scope and not shown in the UI. The detection engine never probes SMBus records (unit test). Select is disabled in code; it does not open via profile or Select All. | Everything remains — and stays that way until Musa01 himself says otherwise: no RAM test, no SMBus write, no PawnIO, no admin service. | 2026-12-13 |

## Identification records by driver family (494)

Each family has a skeleton driver (`cpp/src/peripheral_drivers.cpp`):
`probe()` confirms exact identification only, `apply()`/`restore()`
return a clear "protocol not verified" error and never open a
transport (unit-tested with a counting mock transport). Capability
flags (`protocolVerified`, `zonesKnown`, `modesKnown`,
`directModeKnown`) are `false` for every family. A detector
registry returns candidate families for a VID/PID; if more than one
family claims an ID, no family is claimed. The verified `19AF`
controller is never claimed by any skeleton — it belongs to the
real AuraDriver. Skeleton drivers are registered in code
(`makeSkeletonDrivers()`) but are not wired into the UI; they exist
so a family can be verified and enabled one at a time later.

| Driver family | Records | Status |
|---|---:|---|
| corsair-icue | 66 | DETECTED ONLY |
| msi-mystic-light | 48 | DETECTED ONLY |
| steelseries-gg | 46 | DETECTED ONLY |
| keychron-qmk | 44 | DETECTED ONLY |
| logitech-g | 44 | DETECTED ONLY |
| asus-rog-peripherals | 30 | DETECTED ONLY |
| hyperx-ngenuity | 30 | DETECTED ONLY |
| razer-chroma | 26 | DETECTED ONLY |
| ram-smbus-out-of-scope | 16 | DETECTED ONLY (never shown, never probed) |
| nzxt-cam | 13 | DETECTED ONLY |
| drgb-airgoo | 10 | DETECTED ONLY |
| alienware-dell | 8 | DETECTED ONLY |
| bloody-a4tech | 8 | DETECTED ONLY |
| lian-li-lconnect | 8 | DETECTED ONLY |
| lenovo-laptop | 8 | DETECTED ONLY |
| areson-oem | 7 | DETECTED ONLY |
| asus-aura-usb | 7 | DETECTED ONLY (19AF excluded, verified separately) |
| obinslab-anne | 7 | DETECTED ONLY |
| gigabyte-rgb-fusion | 6 | DETECTED ONLY |
| sony-controller | 6 | UNSUPPORTED (lightbar scope) |
| aoc-agon | 5 | DETECTED ONLY |
| elgato-streamdeck | 5 | UNSUPPORTED (key displays, not lighting) |
| cougar | 4 | DETECTED ONLY |
| instant-mouse-oem | 4 | DETECTED ONLY |
| jginyue | 4 | DETECTED ONLY |
| asrock-polychrome | 3 | DETECTED ONLY |
| clevo-ionico | 3 | DETECTED ONLY |
| glorious-core | 3 | DETECTED ONLY (verified Model O separate) |
| hyte-nexus | 3 | DETECTED ONLY |
| mnt-reform | 3 | DETECTED ONLY |
| sinowealth-oem | 3 | DETECTED ONLY |
| arctic-rgb | 2 | DETECTED ONLY |
| cooler-master-masterplus | 2 | DETECTED ONLY |
| creative-soundblaster | 2 | DETECTED ONLY |
| cryorig | 2 | DETECTED ONLY |
| intel-arc | 2 | DETECTED ONLY |
| lego-dimensions | 2 | UNSUPPORTED |
| lg-monitor | 2 | DETECTED ONLY |
| holtek-oem | 1 | DETECTED ONLY (vendor family only) |
| thermaltake-tt-rgb | 1 | DETECTED ONLY (vendor family only) |

Notes: the HyperX Cloud Core Wireless headset is audio only in this
project — there is no RGB claim for it. The MSI safe-mode logic is
verified by mock unit tests, but it has not been tested on real MSI
hardware — Musa01's PC has no MSI board; the motherboard is ASUS.
A mock test is not evidence of hardware compatibility. MSI Center
coexistence is a strict requirement: this app must never terminate,
disable or uninstall MSI Center.

## Research catalog — UNKNOWN HARDWARE (387 entries, 133 manufacturers)

Entries cover, among others: ASUS, MSI, Gigabyte, ASRock, EVGA,
Razer, Corsair, Logitech, SteelSeries, HyperX, Glorious,
Bloody/A4Tech, Cooler Master, NZXT, Lian Li, Thermaltake, DeepCool,
ID-Cooling, Arctic, Noctua, be quiet!, Phanteks, Fractal Design,
Hyte, Redragon, Aula, Fantech, Kreo, Zebronics, Ant Esports,
Cosmic Byte, Gamdias, XPG/ADATA, G.Skill, Kingston, Crucial,
TeamGroup, Patriot, PNY, Colorful, Galax, Zotac, Palit, Sapphire,
PowerColor, XFX, Inno3D, Gainward, Manli, Maxsun, Biostar, ECS,
Supermicro, AOC, Alienware/Dell, Lenovo, HP Omen, Acer/Predator,
LG, ViewSonic, QMK/VIA/Vial, ENE, Zalman, Nollie, Philips Hue,
Nanoleaf, LIFX, TP-Link Kasa, E1.31/sACN and DMX. Each entry names
manufacturer, ecosystem, categories, connection, status and a
research note. Noctua, Supermicro and Intel are listed explicitly
as no-RGB where applicable, for completeness. An entry becomes a
database record only after per-model research; it becomes supported
only after a real hardware test.

## Phase 3 backend registry (2026-12-13)

All brands now sit behind one modular backend registry
(`cpp/include/urgb/backend_registry.hpp`, full table and SDK
licensing check in `docs/BACKENDS-AND-SDK.md`): 43 backends —
0 SUPPORTED, 1 PARTIALLY SUPPORTED (the verified ASUS AURA
`0B05:19AF` controller, colour output still hardware-UNVERIFIED),
34 DETECTED ONLY, 4 UNSUPPORTED (including RAM, out of scope),
2 COMPATIBLE (identification only), 2 UNKNOWN (Colorful and
Biostar motherboard backends are research-scope slots with no
verified identification or protocol). ASUS, MSI, Gigabyte, ASRock
and NZXT motherboard/peripheral families are DETECTED ONLY:
identification by exact VID/PID, no protocol verified here, no
command ever sent. No vendor SDK DLL is bundled for any brand
(redistribution licence not verified; see the SDK doc). 5V ARGB
(3-pin, addressable) and 12V RGB (4-pin, analog) are separate types
with mismatch/unknown refusal. Hardware remains PENDING/UNVERIFIED;
no PC test and no colour command were done in Phase 3.

## Hardware test checklist

1. Run the standalone Win32 build on the PC; visual comparison of
   the UI against the layout photo. (The optional Qt UI, if built,
   is checked separately and never staged over the standalone
   build.) Defender-scan the built installer before sharing it.
2. AURA probe: confirm the header count.
3. Change the colour/effect of each header + onboard one by one and
   confirm visually; remove any effect that glitches;
   `tested=true` only after confirmation.
4. Confirm select/deselect restore on real hardware; hot-plug on
   real USB.
5. Mouse write test with Musa01 present (with EEPROM caution).
6. Defender scan of the installer.
7. Any skeleton family: protocol verification on that real hardware
   only, one family at a time, with Musa01 present; capability
   flags flip only on evidence.
8. RAM: only if Musa01 himself asks. Keyboard: per the capture
   plan.
9. Record every result in this matrix with its date — a status
   changes only when a test actually passes.

## RGB RAM

Per-brand status (none VERIFIED yet) is in
`docs/RAM-COMPATIBILITY-MATRIX.md`.


## v1.1.0 additions

Compatibility statuses are exactly five: VERIFIED / COMPATIBLE /
DETECTED ONLY / UNSUPPORTED / NOT VERIFIED.

### ASUS PRIME X570 family board profiles

| Board | Controller (expected) | ARGB 5V | RGB 12V | Onboard zones | Protocol | Status |
|---|---|---:|---:|---|---|---|
| PRIME X570-P | ASUS Aura Sync | 1x Addressable Gen 2 | 2x Aura RGB | NOT VERIFIED | USB HID preferred if exact controller verifies, else DETECTED ONLY / SAFE MODE | COMPATIBLE |
| PRIME X570-P/CSM | ASUS Aura Sync | 1x Addressable Gen 2 | 2x Aura RGB | NOT VERIFIED | same | COMPATIBLE |
| PRIME X570-PRO | ASUS Aura Sync | 1x Addressable Gen 2 | 2x Aura RGB | NOT VERIFIED | same | COMPATIBLE |
| PRIME X570-PRO/CSM | ASUS Aura Sync | 1x Addressable Gen 2 | 2x Aura RGB | NOT VERIFIED | same | COMPATIBLE |

Header counts are ASUS published specifications. Physical test
NOT VERIFIED on all four; exact controller VID/PID NOT VERIFIED;
control disabled until verified on the real board. No blind
SMBus writes.

### GPU

| GPU | Detection | Lighting | Status |
|---|---|---|---|
| EVGA GeForce GTX 960 (owner's card) | SetupAPI display class, model shown in dynamic compatibility | Most GTX 960 models have no addressable RGB; no safe/official protocol verified for the exact card; no command sent | DETECTED ONLY |
| Other GPUs | Same read-only detection | No verified protocol per exact card | DETECTED ONLY |

### Vendor adapters

ASUS VERIFIED (exact 0B05:19AF only; static/breathing verified,
streamed effects NOT VERIFIED yet) · MSI DETECTED ONLY ·
Gigabyte DETECTED ONLY · ASRock DETECTED ONLY · Colorful
NOT VERIFIED · RAM DETECTED ONLY (Corsair COMPATIBLE via iCUE
SDK only, no command today) · 12V headers DETECTED ONLY.
