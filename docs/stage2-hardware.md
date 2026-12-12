# Stage 2 — Hardware backends and compatibility truth

## Verified database (data/device-database.json) — only 4 records
| Device | VID:PID | Status | Evidence |
|---|---|---|---|
| ASUS TUF B850M-E WIFI AURA LED Controller | 0B05:19AF | PARTIALLY SUPPORTED | Probe firmware `AULA3-AR32-0309`, 3 ARGB channels. Visual colour test pending (power was out) |
| Glorious Model O (wired) | 258A:0036 | DETECTED ONLY | 520-byte config read verified. Writing writes to EEPROM, is disabled, test pending |
| Bloody MS68 | 1956:BA11 | UNSUPPORTED | Protocol undocumented. Capture plan: `keyboard-ms68-capture-plan.md` |
| G.Skill Trident Z5 Neo RGB DDR5 | SMBus | DETECTED ONLY | Musa01's restriction: absolutely no test until he himself says so. No SMBus write, no PawnIO |

## AURA driver (cpp/src/aura_driver.cpp)
- Native Windows HID transport (`hid_transport_win.cpp`, SetupAPI +
  hid.dll, no third-party runtime). On non-Windows the transport is
  nullptr and detection reports "could not be determined", never fake
  presence.
- Channels: `onboard` + `argb1..argbN`, each ARGB header with a separate
  tick. Packets go only to selected channels; an unselected header is
  not touched at all (proven by unit test).
- 15 hardware effects (from off to music), all `tested=false` until
  Musa01 confirms every effect with his own eyes. The UI will keep the
  "test pending" label.
- Auto-detect truth: the controller reports the header count, but which
  header has a fan/strip plugged in cannot be detected electrically
  (the ARGB data line is one-way). Every header clearly states
  "could not be detected", not a guess.
- Restore: Aura default rainbow on onboard + all headers.
- Bounded retries via DriverManager (Stage 1), driver exception
  isolation retained, ownership gate before every write.

## Mouse (cpp/src/peripheral_drivers.cpp)
- Sinowealth config read: the data interface's 520-byte config is read
  via the ctrl interface feature report; effect/brightness/color are
  parsed from the verified layout (R/G/B bytes 57/59/58).
- Writing is deliberately not implemented: it writes to EEPROM/profile.
  First a config backup, then one colour test in Musa01's presence, and
  only then will writing be turned on. DPI/buttons/profile are never touched.

## Keyboard Bloody MS68
- Presence is detected via USB, and no command is ever sent.
- The path to a solution is KeyDominator USB capture; the plan is in a
  separate file.

## Research catalog (data/research-catalog.json)
MSI, Gigabyte, ASRock, ASUS (other models), Corsair, Logitech, Razer,
SteelSeries, HyperX, Cooler Master, NZXT, Lian Li, Thermaltake,
DeepCool, Kingston, TeamGroup, ADATA, Sapphire, PowerColor — all
entries are `UNKNOWN HARDWARE`. A brand/ecosystem name is not support.
An entry will go into the verified database only when the exact model is
verified on actual hardware. There is no path in the code at all to stop,
disable, or uninstall any vendor app, including MSI Center.

## Detection engine (cpp/src/detection.cpp)
- Enumerates HID and matches VID/PID against the verified database.
- An HID device not found in the database becomes `UNKNOWN HARDWARE`
  and never receives a command.
- The SMBus/RAM record is never probed (Musa01's restriction is in the code).

## Actual hardware test after power returns (pending)
1. Qt6 + MSVC build on the PC, Windows HID transport compile verification.
2. AURA probe: confirm the firmware, channel count, and config table.
3. Tick each header one by one and change its colour; Musa01 confirms
   which headers actually have fans plugged in; test the effects one by
   one, and any that glitch will be removed from the list.
4. Mouse config backup, then one careful colour write test.
5. Installer build + Defender scan.
