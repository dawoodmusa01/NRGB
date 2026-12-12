# Stage 2 Report — Universal Hardware Support (2026-12-12)

Stage 2 started on Musa01's approval. Per the workflow, Stage 2 is to be
completed and then work stops here; Stage 3 will not start without
approval. Power is out and the PC is off, so hardware testing has not
happened yet — what remains is written clearly below, with no false
completion claim.

## What was built
- **Native HID transport** (`cpp/include/urgb/hid_transport.hpp`,
  `cpp/src/hid_transport_win.cpp`): on Windows, SetupAPI + hid.dll,
  enumerate/open/read/write/feature reports, with overlapped IO timeout.
  No third-party runtime, no polling. On a non-Windows build machine the
  transport is nullptr and detection honestly reports "could not be
  determined".
- **ASUS AURA C++ driver** (`aura_driver.hpp/.cpp`): 0B05:19AF,
  motherboard onboard RGB + multiple ARGB headers as separate channels
  (`onboard`, `argb1..argbN`), each header separately selectable/
  deselectable, packets go only to the selected channel. 15 hardware
  effects, all `tested=false` / "test pending" until Musa01 visually
  confirms them. The probe reads the firmware + config table (read-only
  query reports); if the channel count is not certain, a fallback plus a
  clear label is used. Auto-detect truth: whether a fan is plugged into a
  header cannot be detected, and the UI states "could not be detected".
  Restore = Aura default rainbow.
- **Mouse driver** (`peripheral_drivers.hpp/.cpp`): Glorious Model O
  258A:0036 config read + parse (verified layout). Writing was not
  implemented at all — EEPROM caution, `kWriteEnabled=false`, and
  apply() refuses, stating "test pending". Status DETECTED ONLY.
- **Keyboard**: Bloody MS68 1956:BA11 remains UNSUPPORTED; presence is
  detected, and no command is ever sent. The capture plan is written in
  `docs/keyboard-ms68-capture-plan.md`.
- **RAM**: G.Skill Trident Z5 Neo DETECTED ONLY. Musa01's restriction is
  in the code: the detection engine never probes the SMBus record, there
  is no SMBus write, no PawnIO install, and no admin service.
- **Device database** (`data/device-database.json`): only 4 verified
  records, with exact model/revision/category/connection/VID-PID/effects/
  LED count/zones/brightness/speed/save-restore/firmware limits/known
  issues/driver version/status. AURA zones (onboard + 3 headers) and
  15 effects were added.
- **Research catalog** (`data/research-catalog.json`): MSI, Gigabyte,
  ASRock, other ASUS models, Corsair, Logitech, Razer, SteelSeries,
  HyperX, Cooler Master, NZXT, Lian Li, Thermaltake, DeepCool,
  Kingston, TeamGroup, ADATA, Sapphire, PowerColor — 19 entries, all
  `UNKNOWN HARDWARE`. Brand support was not written up as model support.
- **Detection engine** (`detection.hpp/.cpp`): HID enumeration, VID/PID
  match, unknown HID = UNKNOWN HARDWARE, never sent a command.
- Stage 1 ownership/conflict rules remain in force: there is no path in
  the code at all to terminate/disable/uninstall any vendor app, including
  MSI Center, and bounded retries + driver isolation are unchanged.
- Docs: `docs/stage2-hardware.md`, `docs/keyboard-ms68-capture-plan.md`.
- Version 0.2.0.

## Tests (on this machine, actual run)
- CMake configure + build: pass (g++ 13.3, C++20, -Wall -Wextra,
  no warnings).
- Stage 1 unit tests: **28/28 pass** (no regression).
- Stage 2 unit tests: **31/31 pass** — AURA packet shape, firmware/
  config parse, incorrect channel count rejected, only the selected
  header written with the rest untouched, unverified effect refused,
  no effect claimed as tested, mouse config parse/read, mouse write
  refused, keyboard command refused, database 4 records, detection
  present/unknown, RAM never probed, ownership gate (only AURA can be
  selected), research catalog all UNKNOWN.
- The mock transport exists only in unit tests; it is not evidence of
  hardware compatibility.

## What remains (the truth, not a claim)
- Power is out and the PC is off: actual hardware testing has not
  happened. The AURA colour/effect visual confirmation, header count
  probe, mouse write test, installer build, and Defender scan will happen
  on the PC after power returns.
- The Windows HID transport code did not compile here (Linux machine,
  no Windows headers). It will be verified with an MSVC build on the PC;
  until then, no Windows build is claimed.
- The Qt6 UI build will also happen on the PC (the Stage 6 UI remains
  pending as it was).
- Keyboard protocol capture will happen in Musa01's presence; it will
  take half a day or more, and the outcome is not certain.
- RAM only when Musa01 himself says so.
- Resource targets are not claimed yet; benchmarking is in Stage 10.

## Next stage (on approval)
Stage 3 — Device Selection System completed: the full select/deselect
flow with UI, Select All / category select, restore or a clear warning
on deselect, hot-plug/disconnect recovery. (The basic ownership gate has
been running since Stage 1; Stage 3 will turn it into a complete product
feature.)

**Stage 2 stops here. Stage 3 approval is required.**
