# N/RGB v0.14.1 — navigation, responsive layout and flicker report

Owner: Musa01. Licence/copyright: Dawood Musa (GPL-3.0).
Design unchanged: this release only fixes behaviour. Layout, colours,
cards and panels are exactly the supplied design.

## Root causes (from the real Windows screenshot, 2026-12-13)

1. **UI half-size in the top-left, black everywhere else, sidebar
   clicks dead.** The Win32 UI paints into a 2x supersampled memory
   DC (`MM_ANISOTROPIC`, window ext 1280x720, viewport 2560x1440).
   The final `StretchBlt` passed the source size as `DW*2, DH*2`,
   but source coordinates are in the memory DC's *logical* space, so
   it sampled a logical 2560x1440 area of which only the top-left
   quarter held the drawing. The UI therefore rendered at half size
   with black around it, while mouse hit-testing assumed full size:
   a click on the visible "Lighting Studio" mapped to roughly twice
   the intended design point and missed every sidebar item.
2. **Selected sidebar item not highlighted, wave layer invisible.**
   `CreateRoundRectRgn` clip regions take *device* coordinates, but
   the gradient/wave helpers passed logical coordinates, so on the
   2x canvas the clip landed at half position/size and hid the
   purple selected-item gradient and the wave ribbons.
3. **"Motherboard RGB controller not detected".** HID enumeration
   skipped any interface whose open/attributes call failed, so the
   device vanished entirely; the AURA probe also required an exact
   usage-page/usage match (0xFF72/0x00A1) from enumeration. If
   enumeration could not supply usage, a present controller read as
   not detected.

## Fixes

- `StretchBlt` source rect is now the logical design size
  (`DW, DH`); the full canvas lands on the full window.
- Layout fills the whole client area at any window size with
  independent x/y scaling (no letterbox bars, no black empty area);
  mouse mapping divides by the same scales, so painting and
  hit-testing always agree. Minimum track size 880x540; maximized
  and DPI-aware (per-monitor v2 with fallback) handling kept.
- Clip regions are doubled to device coordinates; the selected
  sidebar gradient and wave layer draw where designed.
- All six sidebar pages (Home, Sync Center, Lighting Studio,
  Compatibility, Settings, About) open on click in both the Win32
  and Qt UIs, with a clear purple active highlight and state kept
  across page switches. Unsupported devices stay grey/disabled
  with their explanation.
- HID enumeration falls back to VID/PID parsed from the device
  path and records the device even if open/attributes fail. The
  AURA probe tries the exact usage interface first, then the
  controller's other interfaces, each gated by the same mandatory
  firmware/config identity check; no lighting command is sent to a
  non-answering interface. A new unit test covers probe success
  when enumerated usage is unknown.
- Flicker: painting stays double-buffered with `WM_ERASEBKGND`
  suppressed; the black area was the StretchBlt bug above, not a
  repaint loop. The animation timer only produces frames while
  something actually animates.

## Verification

- Automated: full ctest suite 16/16 pass (Release, native build),
  including the new unknown-usage probe test; release audit and
  Windows x64 cross-build results are in the release notes.
- Renders: every page rendered and read back (dashboard, sync
  center, lighting studio, compatibility, settings, about, plus
  880px small and 1920px large dashboard) — selected highlight
  visible, no overlap, version v0.14.1 shown.
- UNVERIFIED: the actual EXE run on Windows (no Windows machine in
  this environment; no PC test and no colour command were done),
  Qt compile (Qt 6 unavailable here; Qt code updated in step and
  reviewed, not compiled), and real fan colour/detection on the
  owner's PC. Currently works with ASUS motherboards only; support
  for other motherboards is coming soon. RAM stays detected-only /
  grey; no RAM model is VERIFIED.
