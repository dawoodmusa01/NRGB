# N/RGB — Hardware Compatibility Test Matrix

Last updated: 2026-12-12 · Version 0.9.0 · Owner: Musa01

Rule: no device is claimed as supported until its real hardware
communication and functionality have been verified. This matrix
contains only **4 verified records** (the devices in Musa01's actual
PC, `data/device-database.json`). All other manufacturers are
`UNKNOWN HARDWARE` in the research catalog
(`data/research-catalog.json`) — a brand name is not model support.

As of 2026-12-12, the visual test of changing colours on real
hardware has **not** been done yet, and sending colours to hardware
is still disabled in the v0.9.0 test build. What has been verified
is stated plainly below; so is what remains.

Only detected devices are shown in the UI. RAM is out of scope and
is not shown at all.

## Verified records (4)

| Device (database record) | Connection / VID:PID | Status | What is verified | What remains | Date |
|---|---|---|---|---|---|
| ASUS TUF GAMING B850M-E WIFI AURA LED Controller (firmware `AULA3-AR32-0309`) — motherboard onboard RGB + ARGB headers | USB HID `0B05:19AF` | PARTIALLY SUPPORTED | Probe verified: firmware read, 3 ARGB channels from the config table. Onboard + each header is a separate channel/select; only the selected channel receives a packet (unit test). 15 hardware effects in the catalogue, all `tested=false`. Restore = Aura default rainbow (code). | Change colour/effect on real hardware and confirm visually; confirm the header count by probing on the PC; test each effect one by one with Musa01 present (remove any that glitch); deselect restore on real hardware; hot-plug on real USB. Whether a fan/strip is plugged into a header cannot be detected electrically and will never be claimed. | 2026-12-12 (probe first via the Python prototype; C++ driver Stage 2) |
| Glorious Model O (wired) — mouse | USB HID `258A:0036` | DETECTED ONLY | Config read verified: 520-byte report, effect=1 (rainbow) parsed. Presence is detected. | Writing colours: not implemented (it writes EEPROM). The write test will be done with Musa01 present; until then select is disabled, reason "write test pending". DPI/buttons/profile will never be touched. | 2026-12-12 |
| Bloody MS68 — keyboard | USB HID `1956:BA11` | UNSUPPORTED | Presence is detected; no command is ever sent (refusal verified by unit test). | Protocol is not documented. The KeyDominator capture plan is in `docs/keyboard-ms68-capture-plan.md`; capture with Musa01 present, half a day or more, outcome not guaranteed. It stays unsupported until then. | 2026-12-12 |
| G.Skill Trident Z5 Neo RGB DDR5 2x16GB 6000MHz (`F5-6000J3636F16G`) — RAM | SMBus (no VID/PID) | DETECTED ONLY | Only the record exists, with Musa01's restriction noted. RAM is out of scope and not shown in the UI. The detection engine never probes SMBus records (unit test). Select is disabled in code; it does not open via profile or Select All. | Everything remains — and stays that way until Musa01 himself says otherwise: no RAM test, no SMBus write, no PawnIO, no admin service. | 2026-12-12 |

## Research catalog — UNKNOWN HARDWARE (19)

These entries are for research only. Hardware communication has
not been verified for any of these models, they never receive a
command, and they are not shown as supported in the UI. An entry
becomes a database record only after per-model research and a real
hardware test.

| Manufacturer / ecosystem | Categories (research scope) | Status | Date |
|---|---|---|---|
| MSI Mystic Light | motherboard, gpu, ram, fan | UNKNOWN HARDWARE | 2026-12-12 |
| Gigabyte RGB Fusion | motherboard, gpu, ram | UNKNOWN HARDWARE | 2026-12-12 |
| ASRock Polychrome | motherboard, ram | UNKNOWN HARDWARE | 2026-12-12 |
| ASUS Aura Sync (other models) | motherboard, gpu, ram, peripheral | UNKNOWN HARDWARE | 2026-12-12 |
| Corsair iCUE | ram, fan, aio, keyboard, mouse, headset | UNKNOWN HARDWARE | 2026-12-12 |
| Logitech G HUB / Lightsync | keyboard, mouse, headset, speaker | UNKNOWN HARDWARE | 2026-12-12 |
| Razer Synapse / Chroma | keyboard, mouse, mousepad, headset, controller | UNKNOWN HARDWARE | 2026-12-12 |
| SteelSeries GG / PrismSync | keyboard, mouse, headset | UNKNOWN HARDWARE | 2026-12-12 |
| HyperX NGENUITY | keyboard, mouse, headset, ram | UNKNOWN HARDWARE | 2026-12-12 |
| Cooler Master MasterPlus+ | keyboard, mouse, fan, aio, controller | UNKNOWN HARDWARE | 2026-12-12 |
| NZXT CAM | fan, aio, controller, case | UNKNOWN HARDWARE | 2026-12-12 |
| Lian Li L-Connect | fan, aio, case, controller | UNKNOWN HARDWARE | 2026-12-12 |
| Thermaltake TT RGB PLUS | fan, aio, ram, controller | UNKNOWN HARDWARE | 2026-12-12 |
| DeepCool RGB software / motherboard sync | fan, aio, case, controller | UNKNOWN HARDWARE | 2026-12-12 |
| Kingston FURY CTRL | ram | UNKNOWN HARDWARE | 2026-12-12 |
| TeamGroup T-Force RGB | ram | UNKNOWN HARDWARE | 2026-12-12 |
| ADATA XPG RGB | ram, peripheral | UNKNOWN HARDWARE | 2026-12-12 |
| Sapphire TriXX / Nitro+ RGB | gpu | UNKNOWN HARDWARE | 2026-12-12 |
| PowerColor DevilZone RGB | gpu | UNKNOWN HARDWARE | 2026-12-12 |

Note: the HyperX Cloud Core Wireless headset is audio only in this
project — there is no RGB claim for it. The MSI safe-mode logic is
verified by mock unit tests (67/67 blueprint tests), but it has not
been tested on real MSI hardware — Musa01's PC has no MSI board;
the motherboard is ASUS. A mock test is not evidence of hardware
compatibility.

## Hardware test checklist

1. Qt6/MSVC build on the PC; visual comparison of the UI against
   the layout photo.
2. AURA probe: confirm the header count.
3. Change the colour/effect of each header + onboard one by one and
   confirm visually; remove any effect that glitches;
   `tested=true` only after confirmation.
4. Confirm select/deselect restore on real hardware; hot-plug on
   real USB.
5. Mouse write test with Musa01 present (with EEPROM caution).
6. Defender scan of the installer.
7. RAM: only if Musa01 himself asks. Keyboard: per the capture
   plan.
8. Record every result in this matrix with its date — a status
   changes only when a test actually passes.
