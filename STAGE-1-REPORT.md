# Stage 1 Report — Software Foundation (2026-12-12)

Per the workflow, Stage 1 is to be completed and then work stops here.
Stage 2 will not start without Musa01's approval.

## What was built
- `PROJECT-SPEC.md` — Musa01's specification preserved: all stages,
  conflict rules, resource targets, and special restrictions (no RAM test).
- `STAGE-1-PLAN.md` — existing Python prototype inspection, C++20 + Qt6
  architecture, layers, OpenRGB license/suitability review, reuse plan.
- C++20 core library `cpp/` (Qt-free, so it can be tested on any machine):
  - `types.hpp` — compatibility statuses, device record schema,
    command-permission rule (never send a command to an unknown/unsupported device).
  - `json.hpp/.cpp` — dependency-free JSON parser/serializer, rejects
    malformed input.
  - `logger.hpp/.cpp` — structured local log, no telemetry.
  - `config.hpp/.cpp` — profile + config managers, atomic write
    (temp + rename), .bak backup, recovery of the previous valid file
    on corruption, validation.
  - `device_database.hpp/.cpp` — verified records, VID/PID lookup,
    rejects invented statuses.
  - `ownership.hpp/.cpp` — select/deselect, one device one owner,
    device-level read-only on vendor conflict, restoration warning,
    Stage 5 vendor app list (including MSI Center). There is no path in
    the code at all to terminate/disable/uninstall vendor software.
  - `driver.hpp/.cpp` — isolated driver interface, ownership gate before
    every write, exception isolation, bounded retries + backoff.
  - `effects.hpp/.cpp` — Stage 4 catalogue, per-device verified effect
    validation, brightness/speed clamp, HEX color parse.
- `CMakeLists.txt` — C++20, core + foundation + tests; if Qt6 is found,
  the `urgb_ui` target is built, otherwise it is skipped with a clear message.
- `cpp/app/ui_main.cpp` — Qt Widgets shell placeholder (not the Stage 6 UI,
  only to prove the build path when Qt is available).
- `data/device-database.json` — 4 verified records: ASUS AURA
  (PARTIALLY SUPPORTED), Glorious Model O (DETECTED ONLY), Bloody MS68
  (UNSUPPORTED), G.Skill RAM (DETECTED ONLY, with a note on Musa01's
  restriction). No fake compatibility claims.

## Tests (on this machine, actual run)
- CMake configure + build: pass (g++ 13.3, C++20, -Wall -Wextra, no
  warnings).
- Unit tests: **28/28 pass**. JSON parse/roundtrip/malformed, profile
  save/load/backup/corruption recovery/validation, config save/load,
  unknown device select refused, writes stop immediately on deselect,
  vendor conflict device-level block, select-all refused entries skipped,
  driver ownership gate, driver exception isolation, unverified effect
  rejected, hex color, database load + invented status rejected.
- The foundation executable reads the database and prints the honest
  status of the 4 records; only AURA is allowed commands, and only after
  selection.
- Mock devices exist only in unit tests; they are not evidence of
  hardware compatibility.

## What remains (the truth, not a claim)
- Qt6 is not on this machine, so the Qt UI build did not happen here.
  After power returns, it will be built/tested on the PC with Qt 6 + MSVC.
- The Windows HID backend (AURA C++ driver) is Stage 2 work; the Python
  prototype's protocol knowledge will be reused and the code rewritten.
- Hardware testing has not happened yet: power is out and the PC is off.
  The visual colour-change confirmation, installer build, and Defender
  scan remain pending.
- Resource targets (idle RAM 30–60 MB, CPU 0–1%) are not claimed yet;
  benchmarking will be done on the actual Windows app in Stage 10.
- OpenRGB code was not included: it is under the GPL-2.0 license, and it
  will not be copied/linked without the app's license decision. An SDK
  bridge will be evaluated as an optional backend in Stage 2, after approval.
- No test, SMBus write, PawnIO, or admin service was applied to the RAM.
  The path for sending a command to an unknown device is closed in the code.
- The Noor SOUL/MEMORY/IDENTITY files were not touched.

## Next stage (on approval)
Stage 2 — Universal Hardware Support: first the native backends for
Musa01's actual hardware (ASUS AURA motherboard + ARGB headers), then
database expansion with verified models. Mouse writing and keyboard
protocol research, each with its own caution. RAM only when Musa01 says so.

**Stage 1 stops here. Stage 2 approval is required.**
