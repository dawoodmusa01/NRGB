# NRGB Native 0.1 — Refine Pass: Sidebar, Settings, Right-Side Layout (2026-12-15)

Dawood complaint: side icons still as-is/wrongly placed, Settings and
right-portion icons wrong, overall layout needed improvement.

## Sidebar
- Nav rows 48 high, radius 12, spacing 6, sidebar padding 16.
- Every nav icon in a fixed 36x36 tile (radius 10): inactive subtle
  elevated surface + border, active translucent tint on purple row.
- Icons optically sized 21-23 (Settings gear 21, Sync/Shield 23,
  Home/Palette/Info 22), stroke 2, centred in tile; inactive icon
  brighter than label, active icon+label white, label Medium/SemiBold.
- Top pill nav: 28 tile, 17-19 icon, same logic.
- Logo/preview/sync card aligned to the same 16/24 rhythm.

## Settings
- Six preference rows: 40x40 radius-11 leading icon tiles
  (Zap/Layers/History/Gauge/Power/Bookmark), icon 20 centred,
  text column, toggle in fixed 64-wide right column, vertically
  centred, MinHeight 68, dividers aligned to text column (56 indent).
- Lighting profiles: input/Save/Refresh Height 40 same baseline,
  Refresh icon+label centred; profile rows 40 tile, Apply fixed 96,
  Delete fixed 136, right-aligned.
- Mouse & Keyboard: 44 tiles, badge fixed 168 right column centred.
- Device setup / Diagnostics: right-column alignment, full-width
  Height 40/44 centred buttons.

## Right-side + overall layout
- Banner shield in centred tile, Retry icon+label centred.
- Home device cards 48 tiles, toggles fixed 64 column top-baseline;
  peripheral trio equal 44, chevron 36 circle; Device Zones 40 tiles
  with fixed status/LED/input/info columns; Quick lighting dropdown,
  swatches, brightness icon/value/slider aligned.
- Sync/Studio/Compatibility/About: fixed right columns for badges,
  toggles, values, X-remove (36), chevrons, buttons; spacing rhythm
  8/12/16/24, card padding 24, headings/badges/dividers aligned.
- Icon inner geometry re-centred (shield check 8.4,11.9 ->
  10.8,14.3 -> 15.6,9.5, centroid on shield centre).

## Verification
- tests/run_tests.py: 745 passed, 0 failed (refine group added;
  two stale assertions updated to the new tile/shield geometry).
- tools/validate.py: 151 PASS, 0 failures.
- Mocks regenerated all pages; Home/Settings/Studio read back:
  sidebar tiles centred, Settings six rows aligned, right controls
  in fixed columns. Mocks are renders, not Windows screenshots.
- NOT VERIFIED: Windows compile/run, smoothness, DPI, real-light
  Apply. Safety unchanged: ASUS only VERIFIED, ASRock DETECTED
  ONLY, MS68/Model O PENDING CAPTURE zero-write, RAM/GPU blocked,
  version 0.1.
