# N/RGB WinUI — hardware matrix

GPL-3.0 · © Dawood Musa
14 December 2026. This matrix describes what the WinUI track may do
with hardware today. The WinUI app itself never talks to hardware
directly: every command goes to our own Neuro Engine
(`neuro-engine.exe` beside the app), and the UI only claims what the
engine confirmed in `appliedChannels`. Detection is not support.

## Unified Capability Matrix (V1.2–V1.4)

| MANUFACTURER | DEVICE/MODEL | DETECTION | CONTROL | EFFECTS | VERIFICATION |
|---|---|---|---|---|---|
| ASUS | TUF GAMING B850M-E WIFI (`0B05:19AF`) | USB HID + Engine Detect | Yes (authorised channels only) | Engine-reported effects | VERIFIED |
| ASUS | PRIME X570-P / -PRO series | Board profile catalogue | No (zero-write) | None | COMPATIBLE |
| Corsair | Corsair RGB controllers / peripherals | USB HID / Engine Detect | No (zero-write) | None | NOT VERIFIED |
| G.SKILL | Trident Z5 Neo DDR5 RAM | Engine Detect | No (SMBus/SPD blocked) | None | BLOCKED |
| Bloody | MS68 Keyboard (`1956:BA11`) | USB HID / Engine Detect | No (zero-write) | None | PENDING CAPTURE |
| Glorious | Model O Mouse (`258A:0036`) | USB HID / Engine Detect | No (zero-write) | None | PENDING CAPTURE |
| Razer | Mouse / keyboard (`1532:xxxx`, catalogue identity) | USB HID / Engine Detect | No (zero-write) | None | PENDING CAPTURE |
| NVIDIA / AMD | GPU RGB (`GeForce` / `Radeon`) | Engine Detect | No (I2C blocked) | None | BLOCKED |

## Labels used in the app

| Label | Meaning | Writes? |
|---|---|---|
| VERIFIED | Physically tested on the owner's exact hardware. | Yes |
| EXPERIMENTAL | Own driver implemented, physical test on that exact device still pending. Zone must be picked and both owner-present checkboxes ticked; engine re-checks both gates. Volatile writes only, no save-to-flash. | Only after confirmation |
| PENDING CAPTURE | Protocol not yet captured/documented. Shown with reason. | Never — zero writes |
| BLOCKED | Deliberately refused for safety (RAM SPD/SMBus, GPU I2C). Shown with reason. | Never — zero writes |
| Detected only | Named from identification data; no driver claim. | Never |

## Verified

| Hardware | Identity | What is verified | Limits |
|---|---|---|---|
| ASUS TUF GAMING B850M-E WIFI motherboard LED controller | USB HID `0B05:19AF` | Static, breathing, colours, brightness, speed; both used 5V ARGB headers. Confirmed on the owner's PC (Electron build, same engine). | Third header unused/unverified. Streamed-effect smoothness fix still needs the owner's Apply test. WinUI shell itself not yet run on Windows. |

Only ASUS is VERIFIED. Nothing else is claimed as supported.

## Experimental (active, confirmation-gated, owner test pending)

Implemented in the engine and selectable in Compatibility when the
exact device is present; each needs an owner-present physical test on
that exact board/device before it can become VERIFIED.

| Family | Identity (exact match required) | Notes |
|---|---|---|
| MSI motherboard lighting | 40 catalogue identities (1462 board-code PIDs + `0DB0:0076`) | Variant by feature-report length; save byte always 0. |
| Gigabyte ITE USB controllers | `048D:5702 / 5711 / 8297 / 8950` | SMBus variants refused. Direct ARGB chunking. |
| ASRock USB controller | `26CE:01A2` | Save-to-flash commit never built; SMBus generation refused. |
| HP OMEN 30L | `103C:84FD` | 7 zones. |
| Bloody B820R keyboard | `09DA:FA10` | RGB only. Not the owner's keyboard; packets are never assumed to fit another model. Note: its identification record in `device-database.json` says DETECTED ONLY / protocol unverified — the engine's reported `drivers[]` state is what the Compatibility page shows, and no write happens unless the engine reports EXPERIMENTAL and both confirmations are ticked. |
| NZXT Hue 2 | `1E71:2001` | RGB only. |
| NZXT RGB & Fan Controller | `1E71:2009` | Fan/pump fields never touched. |
| Logitech G203 Lightsync | `046D:C092` | RGB only. |
| Logitech G213 | `046D:C336` | RGB only. |
| SteelSeries Arctis 5 | `1038:12AA` | RGB only. |

## Pending capture (refused, zero writes)

| Hardware | Identity | Why |
|---|---|---|
| Colorful motherboard lighting | — | No identity/packet facts captured; nothing invented. |
| HP OMEN keyboard | — | PID not guessed. |
| Bloody MS68 (owner's keyboard) | `1956:BA11` | Protocol undocumented; needs own USB capture, one variable at a time, profile backup first. |
| Glorious Model O (owner's mouse) | `258A:0036` | RGB-only path planned; profile backup + owner-present first write. DPI/settings are never touched. |

## Blocked / detected only

| Hardware | Status | Rule |
|---|---|---|
| RAM (incl. owner's G.Skill Trident Z5 Neo DDR5) | Detected only / BLOCKED | No SMBus/SPD writes ever; SPD range hard-blocked in the engine. No experiments on the owner's RAM. |
| GPU (incl. owner's EVGA GTX 960) | Detected only / BLOCKED | No I2C writes. |
| ASUS PRIME X570-P / -P/CSM / -PRO / -PRO/CSM | COMPATIBLE profile, control disabled | From published specs (1× 5V ARGB Gen2 + 2× 12V RGB); exact controller unverified until a real-board test. |
| 495 identification records in `device-database.json` | Detected only / unsupported | Public VID/PID identification so the app can name hardware it sees (479 USB-HID, 16 SMBus records). A record here never authorises a command. |

## Safety rules (engine-enforced, UI mirrors them)

- Exact VID/PID identity match before any command; unknown hardware
  is read-only / Safe Mode.
- Success is only engine-confirmed `appliedChannels`; skipped
  channels leave the synced set; failed zone selection rolls back.
- Zone select applies immediately; deselect restores firmware
  rainbow; OFF is a real `effect:"off"` apply; ON reapplies the look.
- Conflict with another lighting program → Safe Mode banner +
  Check Again; vendor apps are never terminated, no injection.
- 5V addressable and 12V headers kept separate; no blind SMBus/EC
  probing or writes; no save-to-flash; stop-on-error, no retry loop.
- No guessed packets, no other software's name in code or UI.

## Still to verify on real hardware

1. WinUI shell on the owner's PC: opens, splash, tray, icon,
   sharpness, detect shows the ASUS controller, Apply changes the
   real lights, OFF/ON, deselect-restore, conflict Safe Mode.
2. Each EXPERIMENTAL family on its exact board/device, owner present.
3. MS68 keyboard capture, then Glorious Model O (RGB only), RAM last
   (still blocked by design).
4. Third ASUS header, sleep/resume, clean install + uninstall.

## V1.5 Driver Center Separation
- Driver inventory (`DriverInventoryService` / `DriverCenterPage`) is strictly read-only and separate from RGB write permissions.
- Motherboard chipset & controller database (`MotherboardCompatibilityDatabase`) covers ASUS, MSI, GIGABYTE, and ASRock across AM5/AM4/Intel without claiming whole-brand compatibility.

## V1.6 Universal Discovery Note
- Storage (`SATA`/`NVMe`), Graphics (`Integrated`/`Dedicated`), and Unknown Hardware IDs are inventoried read-only; no RAM/SPD or GPU I2C RGB writes are permitted.

## V1.7 Hardware Matrix Qualification Status

- **Catalogued Vendors**: ASUS, MSI, GIGABYTE, ASRock, AMD, Intel, NVIDIA, Realtek, Qualcomm, MediaTek, Broadcom, Corsair, G.SKILL, Kingston, TeamGroup (`PASS` metadata registry).
- **Physical Hardware Verification**: `NOT VERIFIED` across all listed motherboards, GPUs, NICs, and RAM modules until tested on physical Windows 10/11 x64 hardware.

## V1.8 Rust Vendor Matrix
- `nrg-hardware::identify_manufacturer` covers ASUS, MSI, GIGABYTE, ASRock, AMD, Intel, NVIDIA, Realtek, Qualcomm, MediaTek, Broadcom, Corsair, G.SKILL, Kingston, and TeamGroup (`RUST IMPLEMENTED`, `NOT VERIFIED` on physical hardware).

## V1.9 RGB Hardware Matrix
- **ASUS TUF GAMING B850M-E WIFI**: `DETECTED ONLY / PENDING CAPTURE` (`NOT VERIFIED` on physical hardware).
- **All 8 RGB Manufacturer Adapters**: `IMPLEMENTED` in Rust with `NOT VERIFIED` physical hardware status.
