# Stage 1 Report — Software Foundation (2026-12-12)

Workflow ke mutabiq Stage 1 mukammal karke yahan rukna hai. Stage 2
Dawood ki approval ke baghair shuru nahi hoga.

## Kya bana
- `PROJECT-SPEC.md` — Dawood ki specification mehfooz, saare stages,
  conflict rules, resource targets aur khaas pabandiyan (RAM test nahi).
- `STAGE-1-PLAN.md` — existing Python prototype inspection, C++20 + Qt6
  architecture, layers, OpenRGB license/suitability jaiza, reuse plan.
- C++20 core library `cpp/` (Qt-free, taake har machine par test ho):
  - `types.hpp` — compatibility statuses, device record schema,
    command-permission qaaida (unknown/unsupported ko command kabhi nahi).
  - `json.hpp/.cpp` — dependency-free JSON parser/serializer, malformed
    input reject.
  - `logger.hpp/.cpp` — structured local log, koi telemetry nahi.
  - `config.hpp/.cpp` — profile + config managers, atomic write
    (temp + rename), .bak backup, corrupt file par previous valid
    recovery, validation.
  - `device_database.hpp/.cpp` — verified records, VID/PID lookup,
    invented status reject.
  - `ownership.hpp/.cpp` — select/deselect, ek device ek owner, vendor
    conflict par device-level read-only, restoration warning, Stage 5
    vendor app list (MSI Center samet). Vendor software terminate/
    disable/uninstall karne ka koi raasta code mein hai hi nahi.
  - `driver.hpp/.cpp` — isolated driver interface, ownership gate har
    write se pehle, exception isolation, bounded retries + backoff.
  - `effects.hpp/.cpp` — Stage 4 catalogue, per-device verified effect
    validation, brightness/speed clamp, HEX color parse.
- `CMakeLists.txt` — C++20, core + foundation + tests; Qt6 mile to
  `urgb_ui` target, na mile to saaf message ke saath skip.
- `cpp/app/ui_main.cpp` — Qt Widgets shell placeholder (Stage 6 UI nahi,
  sirf build raasta sabit karne ke liye jab Qt mile).
- `data/device-database.json` — 4 verified records: ASUS AURA
  (PARTIALLY SUPPORTED), Glorious Model O (DETECTED ONLY), Bloody MS68
  (UNSUPPORTED), G.Skill RAM (DETECTED ONLY, Dawood ki pabandi note ke
  saath). Koi fake compatibility claim nahi.

## Tests (is machine par, asal run)
- CMake configure + build: pass (g++ 13.3, C++20, -Wall -Wextra, koi
  warning nahi aayi).
- Unit tests: **28/28 pass**. JSON parse/roundtrip/malformed, profile
  save/load/backup/corruption recovery/validation, config save/load,
  unknown device select refuse, deselect par write foran band, vendor
  conflict device-level block, select-all refused skip, driver ownership
  gate, driver exception isolation, unverified effect reject, hex color,
  database load + invented status reject.
- Foundation executable database parh kar 4 records ki honest halat
  print karta hai; sirf AURA ko select ke baad command allowed hai.
- Mock devices sirf unit tests mein hain; ye hardware compatibility ka
  saboot nahi hain.

## Kya baaki hai (sach, claim nahi)
- Qt6 is machine par nahi hai, is liye Qt UI build yahan nahi hua.
  Light aane ke baad PC par Qt 6 + MSVC se build/test hoga.
- Windows HID backend (AURA C++ driver) Stage 2 ka kaam hai; Python
  prototype ka protocol knowledge reuse hoga, code dobara likha jayega.
- Hardware test abhi nahi hua: light gayi hai, PC band hai. Rang
  badalne ka visual confirm, installer build aur Defender scan baaki.
- Resource targets (idle RAM 30–60 MB, CPU 0–1%) abhi claim nahi;
  benchmark asal Windows app par Stage 10 mein hoga.
- OpenRGB code shamil nahi kiya: GPL-2.0 license hai, app ke license
  faislay ke baghair copy/link nahi hoga. SDK bridge optional backend ke
  tor par Stage 2 mein evaluate hoga, approval ke baad.
- RAM par koi test, SMBus write, PawnIO ya admin service nahi lagayi.
  Unknown device ko command bhejne ka raasta code mein band hai.
- Noor SOUL/MEMORY/IDENTITY files ko haath nahi lagaya.

## Agla stage (approval par)
Stage 2 — Universal Hardware Support: pehle Dawood ke asal hardware ke
native backends (ASUS AURA motherboard + ARGB headers), phir database
expansion verified models ke saath. Mouse likhna aur keyboard protocol
research apni apni ehtiyaat ke saath. RAM tabhi jab Dawood kahe.

**Stage 1 yahan rukta hai. Stage 2 ki approval chahiye.**
