# N/RGB — Minimal UI Blueprint + MSI Safe Mode Report (2026-12-12)

Dawood ka bheja hua layout (photo) aur blueprint mukammal transfer ho gaya.
App ka naam har jagah **N/RGB** hai — UI title, sidebar, installer
(`NRGB-Setup.exe` / `NRGB.exe`, slash file naam mein nahi chal sakta),
docs. Purana naam project mein kahin nahi bacha (grep se verify).
Plan pehle likha gaya: `NRGB-UI-PLAN.md`. Existing architecture aur
unrelated files preserve hain; Noor SOUL/MEMORY/IDENTITY ko haath nahi laga.

## 1. Benefits / gains
- Photo wala layout bilkul waisa hi: dark navy, triangle logo + N/RGB,
  sidebar Home (purple selected)/Settings/About, Running green dot,
  top bar (green tick All Systems OK, Selected Devices x/total, Profile
  Default), left Devices card (icon, generic naam, chhoti tafseel,
  purple toggle, halat), right Lighting Control (effect dropdown,
  rainbow color bar, Brightness %, Speed %).
- Sachhai barqarar: RGB ON sirf asal CONTROL ACTIVE par; RAM disabled
  test baaki, Keyboard UNSUPPORTED, Mouse write test baaki; headers
  utne hi jitne detect hon; specific model naam UI par kabhi nahi;
  sirf asal detected devices, invented naam nahi.
- MSI safe mode asal code mein hai: sirf MSI Center chal raha hona
  conflict nahi; verified conflict/unknown ownership par us device ki
  writes band, queued cancel, ownership release, restore koshish
  sachhi halat ke saath, SAFE MODE panel (N/RGB control: Released,
  Check Again), baaki devices chalte rahen, recovery par device
  deselected hi rehta hai aur user khud select karta hai.
- Device states blueprint walay saaray: DETECTED, SELECTED,
  CONTROL ACTIVE, DESELECTED, DEFAULT/FIRMWARE CONTROL,
  CONFLICT DETECTED, SAFE MODE, UNSUPPORTED, DISCONNECTED,
  UNKNOWN OWNERSHIP.
- Deselect par pending writes cancel, restore jahan supported,
  deselect kabhi RGB OFF nahi. Shutdown par queued writes cancel.

## 2. Losses / risks
- Qt6 is machine par nahi aur light gayi hai, PC band hai: Qt UI ka
  asal build aur photo se visual muqabla PC par light aane ke baad hoga.
  UI code likha aur dashboard model test shuda hai, lekin screen par
  dekha nahi gaya — ye claim nahi kiya ja raha.
- Asal MSI conflict hardware par test nahi hua (Dawood ke PC par MSI
  board hai hi nahi; motherboard ASUS hai). Safe mode logic mock tests
  se verify hai, hardware compatibility ka saboot nahi.
- "Check Again" ka asal ownership check backend PC par verify hoga;
  tab tak UI unknown ownership bhejti hai aur safe mode barqarar rehta
  hai — jhoota "free hai" dawa nahi.
- RAM test/select ab bhi band hai jab tak Dawood na kahe; keyboard
  unsupported; mouse write test baaki. Resource benchmark abhi nahi
  (Stage 10), idle RAM/CPU ka dawa nahi kiya gaya.

## 3. What changed / planned
Files changed:
- `NRGB-UI-PLAN.md` (naya, implementation plan)
- `cpp/include/urgb/device_state.hpp` (naya: states, restoration,
  ownership evidence, safe mode info)
- `cpp/include/urgb/selection.hpp`, `cpp/src/selection.cpp`
  (safe mode, assessOwnership, checkAgain, deviceState, applyEffect,
  queued cancel on deselect/conflict, restoration tracking)
- `cpp/include/urgb/driver.hpp`, `cpp/src/driver.cpp`
  (write queue, per-device cancel, shutdown)
- `cpp/include/urgb/ui_model.hpp`, `cpp/src/ui_model.cpp`
  (N/RGB dashboard view-model: sidebar, top bar, device rows,
  headers ginati, safe-mode panel, lighting panel)
- `cpp/app/ui_main.cpp` (photo walay layout par mukammal Qt UI, N/RGB)
- `cpp/tests/test_nrgb.cpp` (naya, blueprint tests)
- `CMakeLists.txt` (project NRGB 0.4.0, nrgb_ui target output NRGB,
  nrgb_tests)
- `README.md`, `src/noor_argb.py`, `src/devices.py`, `src/hidwin.py`
  (naam N/RGB / NRGB installer)
- `docs/nrgb-ui-safe-mode.md` (naya), ye report

Tests (asal run, is machine par):
- Build saaf, koi warning nahi (g++ C++20 -Wall -Wextra).
- Stage 1: 28/28, Stage 2: 32/32, Stage 3: 39/39 (regression nahi;
  ek warning wording wapas asal ki gayi taake purana test pass rahe).
- N/RGB blueprint: 67/67 — MSI installed/running without control
  conflict nahi, Mystic actively controlling, exclusive-access
  conflict, unknown ownership, ek device conflict baaki active,
  deselect restoration confirmed/unconfirmed, disconnect/reconnect
  (safe mode khud recover nahi), shutdown during operation,
  repeated conflict/recovery cycles, dashboard layout/naam/headers
  0-1-4 ginati/RGB ON sachhai/safe-mode panel fields, RAM/keyboard/
  mouse pabandiyan.
- Kul 166/166, ctest 4/4 pass. Python prototype compile check pass.
- Mock sirf unit tests mein hai; hardware compatibility claim nahi.

Hardware verification status: nahi hua — light gayi hai, PC band hai.
Light aane par: Qt UI build PC par, photo se visual muqabla, AURA
rang/effect aur header ginati asal test, installer build + Defender
scan, Check Again asal ownership check verify.

Planned next: Dawood ki approval par Stage 4 (RGB Effects Engine)
spec ke mutabiq, ya pehle light aane par hardware test — jo Dawood kahe.
