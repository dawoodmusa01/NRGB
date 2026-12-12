# Stage 1 — Technical Implementation Plan

## Existing project inspection (2026-12-12)
Python prototype `src/` mein hai: `noor_argb.py` (447 lines, tkinter GUI,
tray, install/uninstall, settings), `devices.py` (243 lines, ASUS AURA
0B05:19AF channels/headers/effects, Glorious Model O 258A:0036 config
read, Bloody MS68 1956:BA11 presence), `hidwin.py` (290 lines, Windows
HID via ctypes), `probe.py`, `aura_test.py`.
Verified halat README ke mutabiq: AURA probe firmware `AULA3-AR32-0309`,
3 ARGB channels; mouse config read verify (effect=1, 520-byte report),
likhna band; keyboard support nahi; RAM tick disabled, test pabandi.
Rang badalne ka visual test, installer build aur Defender scan light
jaane se baaki hain. PC band hai, hardware test abhi mumkin nahi.

## Architecture (C++20 + Qt 6 Widgets)
```
cpp/
  include/urgb/   public interfaces (core, Qt-free)
  src/            core implementation
  app/            entry point; Qt Widgets UI jab Qt6 mile, warna console
  tests/          unit tests (mock devices sirf yahan)
data/             device-database.json (verified entries only)
docs/             backend notes
```
Core library Qt par depend nahi karti taake unit tests kisi bhi machine
par chalen aur UI layer alag rahe. Windows par Qt 6 Widgets UI, native
Win32/HID (`hid.dll`/`setupapi`) backends, tray icon, single instance.

Layers aur zimmedari:
- UI Layer: Qt Widgets, dark theme, Dashboard/Devices/Lighting/Effects/
  Profiles/Compatibility/Settings/Logs (Stage 6 mein mukammal).
- Device Detection Engine: event-driven enumeration (USB/HID), hot-plug
  notifications, bounded polling sirf jahan lazmi.
- Device Database: JSON records, exact model + VID/PID + status; unknown
  device ko command kabhi nahi.
- Hardware Driver Manager: har backend isolated; driver exception crash
  nahi karti, error log hoti hai, baaki devices chalte rehte hain.
- RGB Effects Engine: settings validation, hardware-side modes preferred,
  software animation sirf jahan zaroori aur timer-bounded.
- Device Ownership Manager: select = ownership acquire, deselect =
  commands band + ownership release + restore jahan supported, warna
  wazeh warning. Ek device ek owner.
- Conflict Detection Engine: vendor processes/services ki pehchan,
  device-level conflict, read-only mode. MSI Center ya kisi vendor app ko
  terminate/disable/uninstall kabhi nahi; BIOS kabhi nahi chhedna.
- Profile Manager: JSON profiles, atomic write (temp + rename), backup,
  corrupt par previous valid recovery, validation pehle.
- Configuration Manager: app settings JSON, schema version, rollback.
- Recovery/Logging Engine: structured log, bounded retries + backoff,
  disconnect recovery, safe shutdown.

## OpenRGB jaiza (license + suitability)
- OpenRGB GPL-2.0 (or later) hai. Us ka code apni app mein copy/link
  karne se app par GPL obligations aayengi; Dawood ki app ka license
  faisla abhi nahi hua, is liye Stage 1 mein OpenRGB code shamil nahi.
- OpenRGB SDK network protocol alag process se baat karta hai; SDK client
  khud likhna (protocol documented hai) license ke lihaz se saaf raasta
  hai, lekin phir OpenRGB ka background process chalana padega jo
  low-resource aur no-conflict waday ke khilaf ja sakta hai.
- Faisla Stage 1: OpenRGB ko sirf compatibility/protocol research
  reference rakho. Apne native backends likho (jaise Python prototype
  mein AURA direct HID se chala). SDK bridge ek optional backend ke tor
  par Stage 2 mein evaluate hoga, Dawood ki approval aur license faislay
  ke baad. Koi code blindly copy nahi hoga.

## Python prototype se reuse
Reuse hoga (knowledge/protocol, code C++ mein dobara likha jayega):
- AURA packet format, channel mapping (onboard + ARGB headers), effects
  table, probe/config-table parsing ka tareeqa.
- Device pehchan: VID/PID, firmware string, channel ginati.
- Auto-detect sachai: header mein kuch laga hai ye detect nahi hota.
- RAM pabandi, mouse EEPROM ehtiyaat, keyboard unsupported halat.
Reuse nahi hoga:
- tkinter GUI, ctypes HID layer, PyInstaller packaging — ye sab
  C++/Qt/native se badlenge.
- Python prototype reference ke tor par `src/` mein rahega, delete nahi.

## Stage 1 deliverable is machine par
Core interfaces + implementation (JSON, logging, config/profile,
device database, ownership/conflict, driver manager, effects validation,
detection records), CMake build, unit tests. Qt6 is machine par nahi hai
aur PC band hai, is liye Qt UI build aur Windows hardware test light
aane ke baad PC par hoga. Resource targets (RAM 30–60MB, CPU 0–1%) abhi
claim nahi; benchmark Stage 10 mein asal app par hoga.
