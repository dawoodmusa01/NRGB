# Stage 2 — Hardware backends aur compatibility sachai

## Verified database (data/device-database.json) — sirf 4 records
| Device | VID:PID | Status | Saboot |
|---|---|---|---|
| ASUS TUF B850M-E WIFI AURA LED Controller | 0B05:19AF | PARTIALLY SUPPORTED | Probe firmware `AULA3-AR32-0309`, 3 ARGB channels. Visual colour test baaki (light gayi thi) |
| Glorious Model O (wired) | 258A:0036 | DETECTED ONLY | 520-byte config read verified. Write EEPROM likhta hai, band hai, test baaki |
| Bloody MS68 | 1956:BA11 | UNSUPPORTED | Protocol undocumented. Capture plan: `keyboard-ms68-capture-plan.md` |
| G.Skill Trident Z5 Neo RGB DDR5 | SMBus | DETECTED ONLY | Dawood ki pabandi: test bilkul nahi jab tak wo khud na kahe. Koi SMBus write nahi, PawnIO nahi |

## AURA driver (cpp/src/aura_driver.cpp)
- Native Windows HID transport (`hid_transport_win.cpp`, SetupAPI +
  hid.dll, koi third-party runtime nahi). Non-Windows par transport
  nullptr hai aur detection "pata nahi chal saka" kehta hai, fake
  presence kabhi nahi.
- Channels: `onboard` + `argb1..argbN` har ARGB header alag tick.
  Sirf selected channels ko packet jata hai; unselected header ko
  bilkul nahi chheda jata (unit test se sabit).
- 15 hardware effects (off se music tak), sab `tested=false` jab tak
  Dawood apni aankh se har effect confirm na kar le. UI mein
  "test baaki" label rahega.
- Auto-detect sachai: controller headers ki ginati batata hai, kis
  header mein fan/strip laga hai ye electrically detect nahi hota
  (ARGB data line ek-tarfa hai). Har header par saaf
  "detect nahi ho saka" likha hai, andaza nahi.
- Restore: Aura default rainbow onboard + saare headers par.
- Bounded retries DriverManager se (Stage 1), driver exception
  isolation barqarar, ownership gate har write se pehle.

## Mouse (cpp/src/peripheral_drivers.cpp)
- Sinowealth config read: ctrl interface feature report se data
  interface ka 520-byte config parha jata hai; effect/brightness/color
  parse verified layout se (R/G/B bytes 57/59/58).
- Write jaan boojh kar implement nahi: EEPROM/profile likhta hai.
  Pehle config backup, phir Dawood ke saamne ek rang test, phir hi
  write on hoga. DPI/buttons/profile kabhi nahi chhedna.

## Keyboard Bloody MS68
- Presence USB se detect hoti hai, command kabhi nahi jata.
- Hal ka raasta KeyDominator USB capture hai, plan alag file mein.

## Research catalog (data/research-catalog.json)
MSI, Gigabyte, ASRock, ASUS (dusre models), Corsair, Logitech, Razer,
SteelSeries, HyperX, Cooler Master, NZXT, Lian Li, Thermaltake,
DeepCool, Kingston, TeamGroup, ADATA, Sapphire, PowerColor — sab
entries `UNKNOWN HARDWARE` hain. Brand/ecosystem ka naam support nahi
hai. Entry verified database mein tabhi jayegi jab exact model asal
hardware par verify ho. MSI Center samet kisi vendor app ko band,
disable ya uninstall karne ka raasta code mein hai hi nahi.

## Detection engine (cpp/src/detection.cpp)
- HID enumerate karke VID/PID se verified database match karta hai.
- Database mein na milne wala HID device `UNKNOWN HARDWARE` banta hai
  aur command kabhi nahi paata.
- SMBus/RAM record kabhi probe nahi hota (Dawood ki pabandi code mein).

## Light aane ke baad asal hardware test (baaki)
1. PC par Qt6 + MSVC build, Windows HID transport compile verify.
2. AURA probe: firmware, channel ginati, config table pakka karna.
3. Ek ek header tick laga kar rang badalna, Dawood confirm kare kis
   header mein asal mein fans lage hain; effects ek ek karke test,
   jo glitch kare wo list se hataya jayega.
4. Mouse config backup, phir ehtiyaat se ek rang write test.
5. Installer build + Defender scan.
