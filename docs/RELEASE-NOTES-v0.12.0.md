# N/RGB v0.12.0 - UI/UX and Performance Hardening

Last updated: 2026-12-12 - Version 0.12.0 - Owner: Musa01

Copyright (C) 2026 Dawood Musa. All rights reserved.

- Truthful labels: App Running, Selected channels / devices,
  LED count (manual) with tooltips (manual setting, not detected).
- Colour preset swatches, live HEX/RGB readout, editable HEX in
  the Qt UI with validation; invalid values send nothing.
- Profile preview, Duplicate action, clearer delete confirmation.
- Compatibility Center with honest backend/status counts.
- Keyboard: Ctrl+1/2/3, F5, Ctrl+Q, Ctrl+Left/Right presets,
  arrow-key brightness/speed in Win32.
- New core ui_ux module with 160 checks; full suite ctest 14/14.
- Layout, responsive/DPI scaling and safety gates preserved.
  RAM remains excluded. No PC test was done; physical RGB
  verification is still pending and no new hardware claim is made.
