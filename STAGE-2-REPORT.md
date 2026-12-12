# Stage 2 Report — Universal Hardware Support (2026-12-12)

Dawood ki approval par Stage 2 shuru hua. Workflow ke mutabiq Stage 2
mukammal karke yahan rukna hai; Stage 3 approval ke baghair shuru nahi
hoga. Light gayi hai, PC band hai, is liye hardware test abhi nahi hua —
jo baaki hai wo neeche saaf likha hai, koi jhooti completion claim nahi.

## Kya bana
- **Native HID transport** (`cpp/include/urgb/hid_transport.hpp`,
  `cpp/src/hid_transport_win.cpp`): Windows par SetupAPI + hid.dll,
  enumerate/open/read/write/feature reports, overlapped IO timeout ke
  saath. Koi third-party runtime nahi, polling nahi. Non-Windows build
  machine par transport nullptr hai aur detection imaandari se
  "pata nahi chal saka" kehta hai.
- **ASUS AURA C++ driver** (`aura_driver.hpp/.cpp`): 0B05:19AF,
  motherboard onboard RGB + multiple ARGB headers alag channels
  (`onboard`, `argb1..argbN`), har header alag select/deselect, sirf
  selected channel ko packet jata hai. 15 hardware effects, sab
  `tested=false` / "test baaki" jab tak Dawood visual confirm na kare.
  Probe firmware + config table parhta hai (read-only query reports),
  channel ginati pakki na ho to fallback + saaf label. Auto-detect
  sachai: header mein fan laga hai ye detect nahi hota, UI par
  "detect nahi ho saka" likha hai. Restore = Aura default rainbow.
- **Mouse driver** (`peripheral_drivers.hpp/.cpp`): Glorious Model O
  258A:0036 config read + parse (verified layout). Write implement
  hi nahi kiya — EEPROM ehtiyaat, `kWriteEnabled=false`, apply()
  "test baaki" keh kar refuse karta hai. Status DETECTED ONLY.
- **Keyboard**: Bloody MS68 1956:BA11 UNSUPPORTED barqarar, presence
  detect hoti hai, command kabhi nahi jata. Capture plan
  `docs/keyboard-ms68-capture-plan.md` mein likha hai.
- **RAM**: G.Skill Trident Z5 Neo DETECTED ONLY. Dawood ki pabandi
  code mein: detection engine SMBus record ko kabhi probe nahi karta,
  koi SMBus write nahi, PawnIO install nahi, admin service nahi.
- **Device database** (`data/device-database.json`): sirf 4 verified
  records, exact model/revision/category/connection/VID-PID/effects/
  LED count/zones/brightness/speed/save-restore/firmware limits/known
  issues/driver version/status ke saath. AURA zones (onboard +
  3 headers) aur 15 effects add hue.
- **Research catalog** (`data/research-catalog.json`): MSI, Gigabyte,
  ASRock, ASUS dusre models, Corsair, Logitech, Razer, SteelSeries,
  HyperX, Cooler Master, NZXT, Lian Li, Thermaltake, DeepCool,
  Kingston, TeamGroup, ADATA, Sapphire, PowerColor — 19 entries, sab
  `UNKNOWN HARDWARE`. Brand support ko model support nahi likha.
- **Detection engine** (`detection.hpp/.cpp`): HID enumerate, VID/PID
  match, unknown HID = UNKNOWN HARDWARE, command kabhi nahi.
- Stage 1 ke ownership/conflict rules barqarar: MSI Center samet kisi
  vendor app ko terminate/disable/uninstall karne ka raasta code mein
  hai hi nahi, bounded retries + driver isolation waisi hi.
- Docs: `docs/stage2-hardware.md`, `docs/keyboard-ms68-capture-plan.md`.
- Version 0.2.0.

## Tests (is machine par, asal run)
- CMake configure + build: pass (g++ 13.3, C++20, -Wall -Wextra,
  koi warning nahi).
- Stage 1 unit tests: **28/28 pass** (regression nahi).
- Stage 2 unit tests: **31/31 pass** — AURA packet shape, firmware/
  config parse, ghalat channel ginati reject, sirf selected header
  likha gaya baaki untouched, unverified effect refuse, koi effect
  tested claim nahi, mouse config parse/read, mouse write refuse,
  keyboard command refuse, database 4 records, detection present/
  unknown, RAM kabhi probe nahi, ownership gate (sirf AURA select
  hota hai), research catalog sab UNKNOWN.
- Mock transport sirf unit tests mein hai; ye hardware compatibility
  ka saboot nahi hai.

## Kya baaki hai (sach, claim nahi)
- Light gayi hai, PC band hai: asal hardware test nahi hua. AURA rang/
  effect visual confirm, header ginati probe, mouse write test,
  installer build aur Defender scan light aane ke baad PC par honge.
- Windows HID transport ka code yahan compile nahi hua (Linux machine,
  Windows headers nahi). PC par MSVC build se verify hoga; tab tak
  Windows build claim nahi.
- Qt6 UI build bhi PC par hoga (Stage 6 UI waisi hi baaki hai).
- Keyboard protocol capture Dawood ke saamne hoga, waqt aadha din ya
  zyada, nateeja pakka nahi.
- RAM tabhi jab Dawood khud kahe.
- Resource targets abhi claim nahi; benchmark Stage 10 mein.

## Agla stage (approval par)
Stage 3 — Device Selection System mukammal: select/deselect ka poora
flow UI ke saath, Select All / category select, deselect par restore
ya wazeh warning, hot-plug/disconnect recovery. (Buniyadi ownership
gate Stage 1 se chal raha hai; Stage 3 usay mukammal product feature
banayega.)

**Stage 2 yahan rukta hai. Stage 3 ki approval chahiye.**
