# Clean-room mechanism study — SignalRGB / OpenRGB / ASUS Aura Sync

Date: 2026-12-13 · Owner: Musa01 · Copyright © Dawood Musa, GPL-3.0

## Rule applied

These products were studied at mechanism/architecture level only:
what problem each layer solves and in what order data flows. No
source code, protocol bytes, packet layouts, effect code or text
was copied or adapted. Every N/RGB driver below is original code
written for this project, and hardware is only commanded through
a path verified on the exact device or through the vendor's own
official, documented SDK. Where neither exists, N/RGB detects
and names the hardware and sends nothing.

Note: no "repo replica" skill exists in this workspace's skill
catalogue (checked 2026-12-13), so the study followed the
project's standing clean-room rule directly.

## Mechanism understood (general architecture)

Universal RGB tools share the same shape, regardless of vendor:

1. **Detection** — enumerate USB HID / SMBus / SMBIOS identity and
   match it against a device database. Identity is not control.
2. **Controller abstraction** — each vendor family gets its own
   driver object with probe / apply / restore, so one vendor's
   write path can never touch another vendor's hardware.
3. **Zones and channels** — a controller exposes named zones
   (onboard, ARGB headers, keyboard, mouse, headset). Selection
   decides exactly which zones a command may touch; deselecting
   a zone is never "lights off".
4. **Effect engine** — effects render to colour frames in
   software; firmware modes are used only where verified.
   Animated effects stream frames; static/off are single writes.
5. **Safety gate** — identity, conflict (vendor app running),
   ownership and status are checked before every write. Unknown
   hardware is read-only. Errors stop; there is no blind retry.
6. **SDK fallback** — where a vendor publishes an official SDK
   (Razer Chroma REST, Corsair iCUE), the driver speaks to the
   vendor's own service instead of guessing a wire protocol.
7. **Profiles** — saved lighting state re-applies through the
   same gate as a manual apply, never around it.

## How N/RGB implements it (original code)

| Mechanism layer | N/RGB implementation |
| --- | --- |
| Detection | `cpp/src/detection.cpp`, `device_database.cpp` (495 identification records), SMBIOS RAM/baseboard read |
| Controller abstraction | `AuraDriver` (ASUS, VERIFIED on 0B05:19AF), `RazerChromaRestDriver`, `CorsairIcueSdkDriver`, `HpOmenDriver` skeleton, universal adapters for MSI/Gigabyte/ASRock/Colorful (detection only) |
| Zones/channels | onboard + argbN channels, grouped peripherals, per-header selection; deselect ≠ off |
| Effect engine | `streaming.cpp` software renderers (~20 fps EC40 frames on the verified ASUS controller), firmware static/off/restore |
| Safety gate | `universal_engine.cpp` protocol selection + safety manager, conflict scan, command queue (FIFO/dedupe/coalesce/expiry), halt on error |
| SDK fallback | `sdk_drivers.cpp`: loopback-only hardened HTTP client for Razer Chroma REST; Corsair DLL probe that never executes the DLL and refuses apply until headers/licence + physical test |
| Profiles | `backend_profiles.cpp`, applied only through the same gate |

## What is deliberately NOT implemented, and why

- Direct USB HID control of Razer/OMEN/MSI/Gigabyte/ASRock/
  Colorful devices: those wire protocols are undocumented.
  Reproducing another project's reverse-engineered protocol work
  would break the clean-room rule and risk hardware loss.
- SMBus RAM writes: no verified safe path; a wrong SMBus write
  can hang a bus. Corsair RAM goes through iCUE's own SDK only.
- HP OMEN control: HP publishes no SDK. DETECTED ONLY.
- Any status above COMPATIBLE without a physical test on the
  exact device with the owner present.

## Promotion path for a new driver

Exact device in hand → identity recorded → official SDK or
documented protocol confirmed → original driver code → mock
tests → physical test with owner → only then VERIFIED and
controllable. This is the same path the ASUS Aura driver took.
