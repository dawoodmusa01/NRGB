# N/RGB v0.14.2 — release notes

Owner: Musa01. Copyright (C) 2026 Dawood Musa. Licensed under GPL-3.0.
Test build, 2026-12-13.

Safety/confirmation merge on top of v0.14.1. The supplied UI design
is unchanged — layout, colours, cards and panels stay exactly as
designed, and the settings/profiles/custom-apply/vendors/12V/RAM-brand
work from v0.14.1 is kept. What changed:

- Explicit controllable capability: backend `detect` now reports
  `controllableChannels` plus a per-header `controllable` flag and
  `status`. Channels are listed only when the controller identity
  probe verified and control is neither in ownership safe mode nor
  halted; `onboard` is listed only when mainboard LEDs were counted.
  The Electron UI enables motherboard/ARGB control only from that
  explicit capability — detection alone no longer enables Apply.
  RAM and peripherals stay grey/detected-only.
- Apply, restore, custom-apply and profile-apply success must be
  explicitly confirmed: `ok:true` with no confirmed channel is now
  reported as a failure with a clear error, never a false "Synced".
  Only requested channels are accepted and duplicates are removed.
  Profile save/list/load/delete are unchanged.
- The Electron `app://` protocol path containment check now uses
  `path.relative` instead of a string-prefix test.
- Version synchronized to 0.14.2 (VERSION file, Electron package,
  backend, resource files, current docs). Historical v0.14.0/v0.14.1
  reports and changelog entries keep their original version.

Honest status, unchanged: currently works with ASUS motherboards
only; support for other motherboards is coming soon. RAM is
detected per DIMM with honest status (CORSAIR COMPATIBLE via iCUE,
G.SKILL/Kingston/ADATA/TEAMGROUP/GeIL/Patriot DETECTED ONLY,
Crucial/KLEVV UNSUPPORTED, nothing VERIFIED) and stays grey in the
UI. No unsafe SMBus/I2C write exists. The motherboard record remains
PARTIALLY SUPPORTED until visual colour testing on the target board.

UNVERIFIED: actual Windows run of this build and real fan
colour/detection on hardware — no PC test and no colour command
were done for this build.
