# N/RGB v0.14.1 — release notes

Owner: Musa01. Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.
Test build, 2026-12-13.

Bug-fix release on top of v0.14.0. The supplied UI design is
unchanged — layout, colours, cards and panels stay exactly as
designed. Fixes, from a real Windows screenshot:

- UI fills the whole window at any size and scales dynamically;
  the half-size top-left UI with black around it is fixed
  (supersampled canvas was stretched from the wrong source rect).
- Sidebar navigation works: Home, Sync Center, Lighting Studio,
  Compatibility, Settings and About all open on click (clicks
  previously landed at twice the intended point). Selected item
  highlight and the sidebar wave layer now draw (clip regions
  fixed to device coordinates).
- AURA controller detection hardened: HID enumeration falls back
  to VID/PID from the device path, and the probe tries the
  controller's other interfaces behind the same firmware/config
  identity check, so a missing usage report no longer reads as
  "not detected". No command is sent to a non-answering interface.

Honest status, unchanged: currently works with ASUS motherboards
only; support for other motherboards is coming soon. RAM is
detected per DIMM with honest status (CORSAIR COMPATIBLE via iCUE,
G.SKILL/Kingston/ADATA/TEAMGROUP/GeIL/Patriot DETECTED ONLY,
Crucial/KLEVV UNSUPPORTED, nothing VERIFIED) and stays grey in the
UI. No unsafe SMBus/I2C write exists. Optional installer/startup
ticks remain off by default.

UNVERIFIED: actual Windows run of this build, Qt compile, and real
fan colour/detection on hardware — no PC test and no colour command
were done for this build. See
docs/NAVIGATION-RESPONSIVE-FLICKER-v0.14.1.md and
docs/BENCHMARK-REPORT-v0.14.1.md.
