# N/RGB — ASUS Aura SDK: availability, licensing and the bundling decision

Last updated: 2026-12-12 · Version 0.10.0 · Owner: Musa01

Copyright © 2026 Dawood Musa. All rights reserved.

## Verdict (read this first)

**No ASUS SDK DLL, COM component, service or HAL package will be
bundled with N/RGB, and N/RGB will not depend on the ASUS Aura SDK
at runtime.** Two independent reasons, either of which is enough:

1. **Redistribution is not verified.** No official ASUS page found
   in this check grants a licence to copy or redistribute Aura SDK
   binaries with a third-party application. Without licence text
   that expressly allows it, bundling is a licence risk, and it
   would also sit badly with N/RGB's GPL-3.0 licensing.
2. **The SDK is not a standalone library.** In its current form it
   is part of ASUS's Lighting Service and needs per-device HAL
   packages — in practice the Armoury Crate / Aura software stack
   installed and running. Depending on it would make N/RGB require
   the very vendor software its conflict policy is designed to
   coexist with, not fight, and would break the standard-user,
   no-service, no-driver design (see
   `docs/ASUS-SECURITY-PERFORMANCE.md`).

The supported path for ASUS motherboards therefore remains
N/RGB's own **verified HID protocol** implementation
(`cpp/src/aura_driver.cpp`, `cpp/src/hid_transport_win.cpp`):
clean-room, standard user, no vendor DLL, no service, no kernel
driver. The code gate that enforces this already exists:
`sdkMayBeBundled()` in `cpp/src/backend_registry.cpp` refuses
bundling unless the licence was actually read and redistribution
verified; for ASUS both flags are false, so nothing is bundled.
A source search on 2026-12-12 confirms there is no Aura SDK,
`AuraServiceLib`, `AURA_SDK` or local REST SDK usage anywhere in
`cpp/`, `CMakeLists.txt` or `installer/`, and the staged Windows
build (`dist/windows/`) contains only `NRGB.exe` and
`NRGB-core.exe` — no third-party DLLs.

## What ASUS actually publishes

There are two different things called "Aura SDK". They must not be
confused.

### 1. Aura SDK v3.1 (Aura Ready developer portal) — current documented form

ASUS's own developer documentation describes Aura SDK v3.1 as a
**COM API** (`AuraServiceLib`, ProgID `aura.sdk.1`,
`IAuraSdk` / `IAuraSdk2`), not a linkable standalone DLL:

- The C++ tutorial imports the type library from the Windows
  registry (`#import "libid:F1AA5209-..."`), creates the object
  with `CreateInstance(..., CLSCTX_INPROC_SERVER)`, then calls
  `SwitchMode()`, `Enumerate(0)`, sets `IAuraRgbLight::Color` and
  calls `Apply()`. It ends by noting the LEDs change on devices
  "with proper HAL installed".
- The Installation page is explicit: "Before programming with
  Aura SDK v3.1, you should install the SDK package and HAL
  packages for all devices which you want to be supported", and
  since version 3.02.04 "Aura SDK v3.1 is released as part of
  Lighting Service library. To install Aura SDK, just install
  Lighting Service library" via `AuraServiceSetup.exe`, which
  installs and registers the files. Unity/UE4 users additionally
  need Aura Layer Manager.
- The Unity page repeats the prerequisite: "the Lighting Service
  (which includes Aura SDK) and Aura Layer Manager should be
  installed first."

So the runtime requirement is an installed, registered ASUS
service stack plus a HAL per device family. That stack is what
Armoury Crate installs today: ASUS's Armoury Crate support page
lists the installer as delivering, among other components,
"Armoury Crate Service", "Aura Service (Lighting Service)",
"ROG Live Service", "ASUS Framework Service" and "ASUS Core SDK".
There is no documented supported way to ship just the SDK part
inside another product, and no documented standalone
redistributable package.

### 2. Aura Ready Game SDK (REST) — also service-based

ASUS also documents a Game SDK REST API served locally at
`http://127.0.0.1:27339/AuraSDK` (acquire/release control,
enumerate devices with LED count, set colours, game events).
This is a client of a locally running ASUS server component,
delivered through Armoury Crate ("Aura Ready - GameSDK …
Required for Aura Ready games supported by Armoury Crate"). It
removes the DLL question but keeps the Armoury Crate dependency,
so it does not change the verdict.

### 3. The old AURA_SDK.dll (v2.x, 2017 era) — beta, stale

The ROG forum "AURA SDK - Latest updates" thread describes the
older SDK as "currently at beta stage", with v2.0–v2.04 releases
in 2017, an `AURA_SDK.dll` plus per-device DLLs (for example
`LED_DLL_forMB.dll`), Visual C++ runtime dependencies, and
long-standing user reports of problems (debug-runtime linkage in
early builds, hangs on some motherboards, missing features such
as DRAM). The thread shows no current maintained release line.
This is not a foundation to build a universal ASUS backend on,
and its licence situation is the same unverified one.

## Motherboard and ARGB header coverage in the SDK

The official device-type table does include motherboards
(`Motherboard`, `0x00010000`) and "LED strips on M/B"
(`Motherboard_LED_Strip`, `0x00011000`), alongside GPU, DRAM,
keyboard, mouse and others. That shows the SDK can address
motherboard lighting and motherboard-connected strips **through
the installed HAL**. What the checked official documentation does
**not** establish:

- that each physical 5V ARGB header is enumerated separately with
  its own LED count, ceiling and per-header colour/effect;
- how 12V RGB headers are distinguished from 5V ARGB headers in
  the enumeration (the voltage distinction N/RGB must never blur);
- behaviour when Armoury Crate / Lighting Service is absent,
  stopped, or holding the device (ownership semantics);
- support for current boards beyond "Aura Ready-compatible"
  marketing language.

In other words, even ignoring licensing, the SDK does not
document the exact per-header guarantees N/RGB's UI and safety
model need. Those guarantees today come from the verified HID
config-table probe (ARGB header count, per-header LED ceiling and
configured count, onboard LED count, 12V header count) in
`AuraDriver::probeHardware` / `channels()`.

## Licensing: what was and was not found

Checked on 2026-12-12 (sources below):

- The Aura Ready / SDK marketing page calls it "the open ASUS
  Aura SDK" in the sense of a developer ecosystem. "Open" there
  is not a licence grant and contains no redistribution terms.
- The v3.1 developer guide pages (installation, tutorials,
  device types) contain no licence text and no statement that
  SDK binaries may be copied, bundled or redistributed with
  third-party software.
- The old SDK FAQ says work developed with the SDK may be
  submitted to ASUS for approval and publication by ASUS. A
  submission/approval route is the opposite of a general
  redistribution right.
- ASUS's general software EULA (not SDK-specific, so not treated
  here as the SDK licence) grants only a limited, personal,
  non-commercial, non-exclusive, non-sublicensable licence to use
  ASUS software as embedded in the product, with one backup copy.
  It grants no redistribution right. If anything, it underlines
  that ASUS software is not freely redistributable by default.

Conclusion: **redistribution permission is unverified, and no
source found grants it.** Under N/RGB's rule — bundle only after
the licence has been read and redistribution verified — the SDK
must not be bundled. This matches the existing registry state
(`licenceRead = false`, `redistributionVerified = false`,
`bundled = false` for the ASUS backends in
`cpp/src/backend_registry.cpp`) and the summary in
`docs/BACKENDS-AND-SDK.md`.

Calling an already-installed SDK on the user's machine (no
bundling) would be a different legal question, but it is still
rejected on engineering grounds: it requires Armoury Crate /
Lighting Service + HALs, creates an ownership relationship with
the vendor stack that the conflict/safe-mode policy deliberately
avoids, cannot be tested without that stack, and would silently
do nothing on machines without it. If this is ever revisited, it
needs its own licence review, its own conflict analysis, and
hardware verification — it must not be added as a quiet fallback.

## What would change this decision

All of the following, not just one:

1. Official ASUS licence text, read in full, expressly allowing
   redistribution of the specific binaries (or a written grant),
   compatible with GPL-3.0 distribution of N/RGB.
2. A documented, supported runtime that does not require
   Armoury Crate / Lighting Service to be installed and running,
   or an explicit product decision to accept that dependency.
3. Documented per-header 5V ARGB vs 12V RGB enumeration with LED
   counts, plus ownership/conflict semantics.
4. Hardware verification on real ASUS boards with the owner
   present, per `verification/HARDWARE-ACCEPTANCE-CHECKLIST.md`.

Until then: **verified HID protocol only.**

## Sources (checked 2026-12-12)

Official ASUS pages:

- ASUS Aura SDK / Aura Ready overview —
  https://www.asus.com/campaign/aura/uk/AURA-ready.php
- ASUS Aura SDK v3.1 Developer's Guide: Installation —
  https://www.asus.com/microsite/aurareadydevportal/installation.html
- ASUS Aura SDK v3.1 Developer's Guide: C++ Tutorial —
  https://www.asus.com/microsite/aurareadydevportal/tutorial_cpp.html
- ASUS Aura SDK v3.1 Developer's Guide: C# Tutorial —
  https://www.asus.com/microsite/aurareadydevportal/tutorial_csharp.html
- ASUS Aura SDK v3.1 Developer's Guide: Python Tutorial —
  https://www.asus.com/microsite/aurareadydevportal/tutorial_python.html
- ASUS Aura SDK v3.1 Developer's Guide: AURA Plugin for Unity —
  https://www.asus.com/microsite/aurareadydevportal/unity_example.html
- ASUS Aura Ready Game SDK Developer's Guide: Device Types —
  https://www.asus.com/microsite/aurareadygamesdk/appendix_b.html
- ASUS Aura Ready Game SDK Developer's Guide: Game SDK (RESTful API) —
  https://www.asus.com/microsite/aurareadygamesdk/game_sdk_restful.html
- ASUS Armoury Crate support / installer contents —
  https://www.asus.com/ph/supportonly/armoury%20crate/helpdesk_download/
- ASUS Aura SDK FAQ (PDF) —
  https://www.asus.com/campaign/aura/fl/download/ASUS_Aura_SDK_FAQ.pdf
- ASUS general software EULA (not SDK-specific; cited only as
  evidence that no general redistribution right exists) —
  https://livechat.asus.com/plugin/static/ASUS_EULA_20251023.pdf

ASUS forum (historical SDK state, user reports — not licence
evidence):

- ROG Forum, "AURA SDK - Latest updates" —
  https://rog-forum.asus.com:443/t5/asus-software/aura-sdk-latest-updates/m-p/681755

Project files relied on: `cpp/src/backend_registry.cpp`
(`sdkMayBeBundled`), `cpp/include/urgb/backend_registry.hpp`,
`cpp/src/aura_driver.cpp`, `cpp/src/hid_transport_win.cpp`,
`docs/BACKENDS-AND-SDK.md`, `LICENSE` (GPL-3.0).
