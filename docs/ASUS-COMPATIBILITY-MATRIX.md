# N/RGB — ASUS Motherboard Compatibility Matrix

Last updated: 2026-12-12 · Owner: Musa01

Licence: Copyright © 2026 Dawood Musa. Licensed under the GNU General Public License v3.0 (see `LICENSE`).

This matrix is the human-readable companion to `data/asus-motherboards.json`. It lists
**representative** ASUS motherboard model families by series, platform and chipset
generation. It is compatibility data, not a support promise: **there is no 100% ASUS
support claim**, the model lists are not exhaustive SKU lists, and this document does
not enable any device or authorise sending commands to anything.

## Status definitions

| Status | Meaning |
|---|---|
| VERIFIED | Probe-verified on real hardware in this project. Only the TUF GAMING B850M-E WIFI (`0B05:19AF`); visual colour confirmation is still pending. |
| COMPATIBLE | The Aura USB motherboard-controller protocol family is established for this series/chipset era, but no board in the entry has been physically tested here. Data only — not enabled support. |
| DETECTED ONLY | Exact controller PID identification only (older addressable-only generation). Protocol variant not implemented or verified here; never commanded. |
| UNSUPPORTED | No verified N/RGB control path for this family today, even where ASUS documents Aura headers. Reclassify only on real-device evidence. |

## Counts

- Family entries: **37** — VERIFIED 1, COMPATIBLE 21, DETECTED ONLY 4, UNSUPPORTED 11.
- Exact controller identifications: **9** — COMPATIBLE 5 (motherboard family), DETECTED ONLY 4 (addressable-only family).
- Existing database (`data/device-database.json`): 37 ASUS identification records with VID `0B05`, of which 4 are motherboard controllers (0B05:18F3, 0B05:1939, 0B05:1AA6, 0B05:1BED), plus the probe-verified `0B05:19AF` device record. The other 33 ASUS records are peripherals/AIO/laptop/vendor-family records, not motherboards, and are excluded here.
- Existing database statuses are unchanged by this matrix: PIDs `18F3`/`1939`/`1AA6`/`1BED` remain
  DETECTED ONLY there until a physical test promotes them. COMPATIBLE in this matrix means
  "protocol family established, physical test pending", never "enabled".

## Rules that apply to every row

- A controller PID is never assigned to a model from series or chipset alone. `—` in the
  VID:PID column means: read the exact PID and config table from the actual device at runtime.
- Header counts appear only where documented for a representative model or probe-verified;
  otherwise the count is unknown and varies by exact model.
- 5V addressable headers (ARGB; ASUS "Addressable Gen 2", 3-pin) and 12V non-addressable
  headers (ASUS "Aura RGB", 4-pin) are separate columns and are never interchangeable.
- Whether a fan or strip is plugged into a header cannot be detected electrically and is
  never claimed. RAM lighting and SMBus access remain out of scope.

## Exact controller identifications

| Controller VID:PID | Family | Status | In existing database |
|---|---|---|---|
| `0B05:1867` | Aura USB addressable-only, generation 1 (early X470/B450 era) | DETECTED ONLY | no — public source, see JSON |
| `0B05:1872` | Aura USB addressable-only, generation 2 (mid-cycle X470/Z390 era) | DETECTED ONLY | no — public source, see JSON |
| `0B05:18A3` | Aura USB addressable-only, generation 3 (X570/Z490 era) | DETECTED ONLY | no — public source, see JSON |
| `0B05:18A5` | Aura USB addressable-only, generation 4 (B550/Z490-refresh era) | DETECTED ONLY | no — public source, see JSON |
| `0B05:18F3` | Aura USB motherboard controller, generation 1 (X570/Z590 era) | COMPATIBLE | yes |
| `0B05:1939` | Aura USB motherboard controller, generation 2 (B660/Z690 era; also seen in B550/Z490 boards) | COMPATIBLE | yes |
| `0B05:19AF` | Aura USB motherboard controller, generation 3 (Z790/B850 era) | COMPATIBLE | yes |
| `0B05:1AA6` | Aura USB motherboard controller, generation 4 (X870E/Z890 era) | COMPATIBLE | yes |
| `0B05:1BED` | Aura USB motherboard controller, generation 5 (latest Z890/B850 era) | COMPATIBLE | yes |

`0B05:19AF` is VERIFIED only on the TUF GAMING B850M-E WIFI probe entry below; on any other
board it is COMPATIBLE, not verified. The four addressable-only PIDs (`1867`/`1872`/`18A3`/`18A5`)
are not in the existing database; they are recorded here from cited public sources as
identification data only.

## Family matrix


### VERIFIED (1)

| Series | Platform | Chipset family | Representative models | Controller VID:PID | 5V ARGB headers | 12V RGB headers |
|---|---|---|---|---|---|---|
| TUF Gaming | AMD | B850 | TUF GAMING B850M-E WIFI | `0B05:19AF` | 3 | unknown |

### COMPATIBLE (21)

| Series | Platform | Chipset family | Representative models | Controller VID:PID | 5V ARGB headers | 12V RGB headers |
|---|---|---|---|---|---|---|
| ROG | Intel | Z890 | ROG MAXIMUS Z890 HERO, ROG MAXIMUS Z890 EXTREME | — (read at runtime) | 3 | unknown |
| ROG | AMD | X870 / X670 | ROG CROSSHAIR X870E HERO, ROG CROSSHAIR X670E HERO | — (read at runtime) | 3 | unknown |
| ROG | Intel | Z790 / Z690 | ROG MAXIMUS Z790 HERO, ROG MAXIMUS Z690 HERO | — (read at runtime) | present, count unknown | present, count unknown |
| ROG | AMD | X570 | ROG CROSSHAIR VIII HERO, ROG CROSSHAIR VIII DARK HERO | — (read at runtime) | present, count unknown | present, count unknown |
| ROG Strix | Intel | Z890 / B860 | ROG STRIX Z890-E GAMING WIFI, ROG STRIX B860-A GAMING WIFI, ROG STRIX B860-I GAMING WIFI | — (read at runtime) | present, count unknown | unknown |
| ROG Strix | AMD | B850 / X870 | ROG STRIX B850-A GAMING WIFI7 NEO, ROG STRIX X870E-E GAMING WIFI, ROG STRIX X870-A GAMING WIFI | — (read at runtime) | 3 | unknown |
| ROG Strix | Intel | Z790 / B760 | ROG STRIX Z790-A GAMING WIFI II, ROG STRIX B760-A GAMING WIFI D4, ROG STRIX B760-F GAMING WIFI | — (read at runtime) | present, count unknown | present, count unknown |
| ROG Strix | AMD | B650 / X670 | ROG STRIX B650E-F GAMING WIFI, ROG STRIX X670E-E GAMING WIFI | — (read at runtime) | present, count unknown | present, count unknown |
| ROG Strix | Intel | Z690 / B660 | ROG STRIX Z690-A GAMING WIFI D4, ROG STRIX B660-A GAMING WIFI D4, ROG STRIX B660-I GAMING WIFI | — (read at runtime) | present, count unknown | present, count unknown |
| ROG Strix | AMD | B550 / X570 | ROG STRIX B550-F GAMING WIFI II, ROG STRIX X570-E GAMING WIFI II | — (read at runtime) | present, count unknown | present, count unknown |
| TUF Gaming | AMD | B850 (other models) | TUF GAMING B850-PLUS WIFI, TUF GAMING B850M-PLUS WIFI | — (read at runtime) | present, count unknown | unknown |
| TUF Gaming | Intel | Z890 / B860 | TUF GAMING Z890-PLUS WIFI, TUF GAMING B860M-PLUS WIFI | — (read at runtime) | 3 | unknown |
| TUF Gaming | AMD | B650 / X670 | TUF GAMING B650-PLUS, TUF GAMING B650M-PLUS WIFI, TUF GAMING X670E-PLUS WIFI | — (read at runtime) | 3 | 1 |
| TUF Gaming | Intel | B760 / Z790 | TUF GAMING B760M-PLUS WIFI, TUF GAMING Z790-PLUS WIFI | — (read at runtime) | 3 | 1 |
| TUF Gaming | AMD | B550 / X570 | TUF GAMING B550-PLUS, TUF GAMING X570-PLUS, TUF GAMING X570-PRO WIFI II | — (read at runtime) | present, count unknown | present, count unknown |
| TUF Gaming | Intel | B660 / Z690 | TUF GAMING B660M-PLUS WIFI D4, TUF GAMING Z690-PLUS WIFI | — (read at runtime) | present, count unknown | present, count unknown |
| Prime | Intel | Z890 / B860 | PRIME Z890-P WIFI, PRIME B860M-A WIFI | — (read at runtime) | present, count unknown | present, count unknown |
| Prime | AMD | B850 | PRIME B850-PLUS, PRIME B850M-A | — (read at runtime) | 3 | unknown |
| Prime | Intel | Z790 / B760 | PRIME Z790-P WIFI, PRIME B760M-A WIFI | — (read at runtime) | present, count unknown | present, count unknown |
| Prime | AMD | B650 / X670 | PRIME B650-PLUS, PRIME X670-P WIFI | — (read at runtime) | present, count unknown | unknown |
| Prime | AMD / Intel | B550 / Z490 | PRIME B550M-A, PRIME Z490-P | — (read at runtime) | present, count unknown | present, count unknown |

### DETECTED ONLY (4)

| Series | Platform | Chipset family | Representative models | Controller VID:PID | 5V ARGB headers | 12V RGB headers |
|---|---|---|---|---|---|---|
| ROG / ROG Strix / TUF Gaming / Prime (older boards) | AMD | X470 / B450 (early) | ROG STRIX X470-F GAMING, ROG STRIX B450-F GAMING II, ROG CROSSHAIR VII HERO | `0B05:1867` | 1 | 2 |
| ROG / ROG Strix / TUF Gaming / Prime (older boards) | AMD / Intel | X470 / Z390 (mid-cycle) | ROG STRIX Z390-E GAMING, ROG MAXIMUS XI HERO | `0B05:1872` | present, count unknown | present, count unknown |
| ROG / ROG Strix / TUF Gaming / Prime (older boards) | AMD / Intel | X570 / Z490 | ROG MAXIMUS XII HERO, TUF GAMING X570-PLUS | `0B05:18A3` | present, count unknown | present, count unknown |
| ROG / ROG Strix / TUF Gaming / Prime (older boards) | AMD / Intel | B550 / Z490 (refresh) | TUF GAMING B550-PLUS, PRIME Z490-A | `0B05:18A5` | present, count unknown | present, count unknown |

### UNSUPPORTED (11)

| Series | Platform | Chipset family | Representative models | Controller VID:PID | 5V ARGB headers | 12V RGB headers |
|---|---|---|---|---|---|---|
| ProArt | Intel | Z890 | ProArt Z890-CREATOR WIFI | — (read at runtime) | 3 | unknown |
| ProArt | AMD | X870 / B850 | ProArt X870E-CREATOR WIFI, ProArt B850-CREATOR WIFI NEO | — (read at runtime) | 3 | unknown |
| ProArt | Intel | Z790 / B760 | ProArt Z790-CREATOR WIFI, ProArt B760-CREATOR D4 | — (read at runtime) | 3 | 1 |
| ProArt | AMD | X670 / B650 | ProArt X670E-CREATOR WIFI, ProArt B650-CREATOR | — (read at runtime) | 3 | 1 |
| Workstation (Pro WS) | AMD | WRX90 / TRX50 | Pro WS WRX90E-SAGE SE, Pro WS TRX50-SAGE WIFI | — (read at runtime) | 3 | 1 |
| Workstation (Pro WS) | Intel | W790 / W680 | Pro WS W790-ACE, Pro WS W680-ACE | — (read at runtime) | present, count unknown | present, count unknown |
| Workstation (WS / Pro WS) | AMD / Intel | X570 / C422 / X299 (older) | Pro WS X570-ACE, WS C422 SAGE/10G, WS X299 SAGE | — (read at runtime) | present, count unknown | present, count unknown |
| Prime (entry level) | AMD / Intel | A620 / H610 | PRIME A620M-A, PRIME H610M-A | — (read at runtime) | present, count unknown | present, count unknown |
| Prime (older, no Aura header listed) | AMD / Intel | A320 / H310 | PRIME A320M-K, PRIME H310M-A | — (read at runtime) | unknown | unknown |
| ROG Strix / Prime (SMBus-era Aura) | Intel | Z270 / Z370 | PRIME Z270-PRO, ROG STRIX Z370-E GAMING | — (read at runtime) | unknown | present, count unknown |
| ROG / ROG Strix (SMBus-era Aura) | AMD | X370 / B350 | ROG CROSSHAIR VI HERO, ROG STRIX B350-F GAMING | — (read at runtime) | unknown | present, count unknown |

Notes per entry — including the TUF GAMING B850M-E WIFI 12V-header evidence conflict
(ASUS tech specs list no Aura RGB header for that model while the probe config table
reports one RGB channel, so no physical 12V header is claimed), mixed-controller eras
where the runtime PID decides the family, and every source — are in
`data/asus-motherboards.json`.

## How an entry can change status

1. A real board is present and its exact controller VID:PID and config table are read.
2. If the PID is a known motherboard-family PID, the family may move from UNSUPPORTED or
   COMPATIBLE toward a physical test — with the owner present.
3. Only a passed visual colour/effect test on that real hardware can create a new VERIFIED
   entry. Simulation or another project's support list never does.
