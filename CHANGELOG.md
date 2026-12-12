# N/RGB — Changelog

Har version ke saath sach likha hai: jo verify hua wo, jo baaki hai
wo bhi. Mock/unit tests hardware compatibility ka saboot nahi hain.

<!-- Parent ke liye jagah: Stage 4+ ki entries yahan, sab se upar,
     naye version number ke saath jodna. Neeche wali entries
     Stage 1-3 + N/RGB UI tak ki hain (2026-12-12). -->

## [Unreleased]
- System tray: rang wala halat icon (hara chal raha, narangi safe
  mode, surkh band), right-click menu Open/Effects/Exit, double
  click se window wapas. Minimize par tray mein (taskbar se gayab),
  X par background mode mein tray mein rehti hai.
- Startup default ON (Dawood ki marzi): Windows ke saath khud start,
  `--minimized` ke saath seedha tray mein. Settings page par asal
  toggles (Start with Windows / Start Minimized / Minimize to Tray /
  Background Mode), band karne ka option saaf. Registry HKCU Run key
  settings ke mutabiq lagti/hat ti hai; installer mein autostart
  checkbox default tick.
- Tray tests 29 checks pass. Qt tray ka asal Windows test light ke
  baad PC par hoga.

## [0.9.0] - 2026-12-12
- Stage 4 effects engine (14 effects), Stage 5 conflict protection,
  Stage 6 pages view-model, Stage 7 profiles/restoration,
  Stage 8 resource policy, Stage 9 safety/rollback,
  Stage 10 tests kul 398 checks ctest 6/6, Stage 12 docs/installer script.
- Hardware test, Qt/Windows build, installer build light ke baad PC par.


<!-- Stage 4 (RGB Effects Engine) se aagay ke stages yahan aayenge. -->

## 0.4.0 — 2026-12-12 (N/RGB minimal UI + MSI safe mode)

- Dawood ke photo walay layout par dashboard: dark navy, triangle
  logo + N/RGB, sidebar Home/Settings/About, top status bar
  (All Systems OK, Selected Devices x/total, Profile Default),
  Devices card, Lighting Control card (effect dropdown, rainbow
  color bar, Brightness %, Speed %).
- Naam har jagah N/RGB (UI, docs, installer `NRGB-Setup.exe` /
  `NRGB.exe`); purana naam project se grep-verify karke hataya.
- MSI safe mode asal code mein: sirf MSI Center chal raha hona
  conflict nahi; verified conflict/unknown ownership par us device
  ki writes band, queued writes cancel, ownership release, restore
  koshish sachhi halat ke saath, SAFE MODE panel (Released +
  Check Again), baaki devices chalte rahen, recovery par device
  deselected hi rehta hai — user khud select karta hai.
- Device states mukammal: DETECTED, SELECTED, CONTROL ACTIVE,
  DESELECTED, DEFAULT/FIRMWARE CONTROL, CONFLICT DETECTED,
  SAFE MODE, UNSUPPORTED, DISCONNECTED, UNKNOWN OWNERSHIP.
  "RGB ON" sirf asal CONTROL ACTIVE par.
- Tests: blueprint 67/67; kul 166/166, ctest 4/4 pass.
- Baaki: Qt6 UI asal build + photo se visual muqabla, hardware rang
  test, installer build + Defender scan — light aane ke baad PC par.
  RAM band, keyboard unsupported, mouse write test baaki.

## 0.3.0 — 2026-12-12 (Stage 3: Device Selection System)

- SelectionManager: desired tick (profile mein save) aur active
  ownership alag alag, ambiguous state nahi. Select = exclusive
  ownership + global sync; deselect = commands band, ownership
  release, previous/default lighting restore jahan supported,
  warna saaf warning. Deselect kabhi RGB OFF nahi, firmware
  reset/erase kabhi nahi.
- Select All / Deselect All, category select/deselect, individual
  select — har device ka natija alag, ek refuse ho to baaki nahi rukte.
- Selection save/restore; absent device pending rehta hai, jhooti
  active halat nahi. Hot-plug diff + disconnect recovery.
- Pabandiyan code mein: RAM select hamesha disabled (status/profile
  se nahi khulta, koi SMBus write nahi); mouse DETECTED ONLY aur
  keyboard UNSUPPORTED select nahi hote; unknown ko command kabhi nahi.
- UI naam generic (Motherboard, Mouse, RAM, Keyboard, ARGB Header
  1...); model naam sirf database/logs mein. Headers utne hi jitne
  detect hon (0/1/4 test shuda); fixed 3-header fallback hatayi.
- Layout-ready UI view-model; ownership conflict bug theek (sirf
  wohi device read-only hota hai).
- Tests: Stage 3 ke 39/39; Stage 1 (28/28) aur Stage 2 (32/32)
  regression pass.

## 0.2.0 — 2026-12-12 (Stage 2: Universal Hardware Support)

- Native Windows HID transport (SetupAPI + hid.dll, overlapped IO
  timeout, koi polling nahi, koi third-party runtime nahi).
  Non-Windows par null transport, detection imaandari se
  "pata nahi chal saka" kehti hai.
- ASUS AURA C++ driver (`0B05:19AF`): onboard + ARGB headers alag
  channels, har header alag select/deselect, sirf selected channel
  ko packet. 15 hardware effects, sab `tested=false` / "test baaki".
  Probe firmware + config table parhta hai (read-only). Header
  occupancy detect nahi hoti — UI saaf kehti hai. Restore = Aura
  default rainbow.
- Mouse driver (Glorious Model O `258A:0036`): config read + parse
  verify; write implement hi nahi (`kWriteEnabled=false`, EEPROM
  ehtiyaat). Status DETECTED ONLY.
- Keyboard (Bloody MS68 `1956:BA11`) UNSUPPORTED barqarar; capture
  plan `docs/keyboard-ms68-capture-plan.md`.
- RAM (G.Skill Trident Z5 Neo) DETECTED ONLY; detection SMBus record
  kabhi probe nahi karta, koi SMBus write/PawnIO/admin service nahi.
- Device database: sirf 4 verified records. Research catalog:
  19 manufacturer ecosystems, sab UNKNOWN HARDWARE.
- Tests: Stage 2 ke 31/31 (baad mein header-count test ke saath
  32/32); Stage 1 regression 28/28.
- Baaki: Windows HID transport MSVC compile verify, hardware rang
  test — light aane ke baad PC par.

## 0.1.0 — 2026-12-12 (Stage 1: Software Foundation)

- `PROJECT-SPEC.md` (Dawood ki spec mehfooz) aur `STAGE-1-PLAN.md`
  (architecture, OpenRGB license/suitability jaiza).
- C++20 core library (Qt-free): types/statuses + command-permission
  qaaida, dependency-free JSON, structured local logger (koi
  telemetry nahi), profile/config managers (atomic write, .bak
  backup, corrupt-file recovery), device database (invented status
  reject), ownership/conflict manager (vendor app terminate karne
  ka raasta code mein hai hi nahi), isolated driver interface
  (ownership gate, exception isolation, bounded retries), effects
  catalogue validation.
- CMake: core + foundation + tests; Qt6 mile to UI target, na mile
  to saaf message ke saath skip.
- Device database ke 4 verified records; koi fake compatibility
  claim nahi. OpenRGB code shamil nahi (GPL-2.0, license faislay
  ke baghair copy/link nahi).
- Tests: 28/28 pass (g++ 13.3, C++20, koi warning nahi).
