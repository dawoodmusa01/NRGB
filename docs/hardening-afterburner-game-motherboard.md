# N/RGB Hardening — Afterburner, Games, Motherboards, Resources

Musa01's instruction (2026-12-12): no compromise on safety, strong code, low resources, runs on any PC, work toward compatibility with every motherboard, no conflict with any software — especially MSI Afterburner — and no conflict with any game.

## MSI Afterburner / RTSS — never a conflict

- Afterburner is a monitoring/overclocking app; it does not run RGB. RTSS is its overlay companion.
- Both are recognised in the conflict catalogue as companion (non-RGB) apps (`controlsRgb = false`).
- Any observation in their name does not make a device read-only, whatever evidence is claimed — they cannot own an RGB device.
- The app never closes, disables, or uninstalls them, and does not touch their sensors/GPU settings. It runs alongside them.
- An actual conflict record (for example, MSI Center verified vendor-owned) is not cleared by an Afterburner/RTSS observation; it is cleared only by verified free evidence.
- Tests: `cpp/tests/test_hardening.cpp` — no Afterburner conflict on any evidence type; an actual conflict remains in place.

## Games — no conflict

- N/RGB never creates an overlay, never injects/hooks into any process, and never reads game memory. There is nothing in the app that would trigger anti-cheat; these principles are bound in code (`game_guard.hpp`) and cannot be opened by a setting.
- While a fullscreen game is running, the software animation FPS cap drops to 10 and detection polling slows to 10 seconds, so CPU/RAM stays free for the game.
- A hardware-side effect keeps running during a game because the device itself runs it; it does not consume CPU.
- In tray/background, the animation timer is off and polling is slow: the app is almost asleep.
- Polling is never faster than 500ms, whatever the setting says.

## Every motherboard — the actual limit, no false claims

- Only a motherboard verified on actual hardware is supported. There is currently only one verified motherboard record in the database: the AURA controller (0B05:19AF) of the ASUS TUF GAMING B850M-E WIFI, PARTIALLY SUPPORTED, with visual colour testing pending until after the light arrives.
- Other manufacturers are UNKNOWN HARDWARE in the research catalogue. A brand name being present is not model support.
- If an unknown motherboard controller is detected, UNKNOWN/unsupported is clearly shown on screen and a command is never sent.
- Database strictness: if a record calls itself FULLY/PARTIALLY SUPPORTED, the code does not trust it blindly. Supported status remains only when USB VID/PID, driver version, verified effects, and manufacturer/model are present; otherwise the record becomes DETECTED ONLY on load. Load is refused on a duplicate record id or a duplicate supported VID/PID.
- A new motherboard becomes supported only when the exact model is tested on actual hardware. That is the path to every motherboard — verified one by one, never guessing.

## Low resources — measured, not claimed

- The frame buffer is reused; if the LED count does not change, there is no per-frame allocation (verified by test).
- The hardening test measures frame generation: 2000 frames x 120 LEDs, average ms/frame is printed and checked to be under 2ms. This is the measured number on this machine, not a target claim for every PC.
- Actual idle RAM/CPU will be measured on Musa01's PC after the light arrives; until then the 30-60MB figure is only an estimate, not a firm claim.

## Other limits that remain as they are

- RAM is out of scope at Musa01's instruction; no SMBus writes.
- The keyboard (Bloody MS68) is unsupported until its protocol is verified. Mouse write testing is pending.
- The strict motherboard safety principle (stop on a single error, do not retry) is being strengthened separately in the safety module.
