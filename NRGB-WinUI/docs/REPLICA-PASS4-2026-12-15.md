# N/RGB Native WinUI 0.1 — Replica Pass 4 (2026-12-15)

Dawood verdict on Pass 3: better, still not like Electron. Root cause
found: the Pass 3 mock was a hand-drawn illustration squeezed into
800 design px with invented badges/tiles/toggles and DejaVu bold —
it matched neither Electron nor the Native XAML.

## Corrected
- Mocks rewritten in design px from Electron source, Inter real
  weights, honest unscrolled heights (Home 1920x1806, Studio
  1920x3036), invented elements deleted, deleted Electron elements
  restored (select box, swatches, trio hub, zone LED inputs, banner
  Retry detection, preview caption, Studio single column + numeric
  editor + nested Advanced panel). Driver-confirm mock added.
- XAML: subtitle 16/26, shell/logo/nav geometry, preview header,
  Quick labels/Studio button/Brightness (software)/Apply to devices,
  secondary transparent, ComboBox h44, card resting shadow, Sync
  bare-icon rows, Compat list rows + duplicate banner removed,
  Settings Electron order/copy + saving-disabled, About single
  column + firmware display, splash gradient/halo/responsive,
  hub 300ms expand + keyboard button, status-dot soft pulse.
- Icons: one 24-unit Lucide-style system, ARGB cable-connector (not
  mains plug), CPU/MemoryStick/keyboard/mouse/headphones/mousepad/
  RefreshCw/Check/Plus/X/Chevron/Fan/cog; Studio WandSparkles/Sun/
  Gauge/Palette/SlidersHorizontal/History/Heart/Activity connected.
  Clean-room recreations, licence note in Styles/Icons.xaml.
- Colour: single OKLCH pipeline (Electron applyColourEngine) for
  studio/preview/sidebar, exact effectColourAt Aurora/Plasma/Fire/
  Ocean, inverted gamma removed, preview-only selectable.
- Gaps closed: numeric RGB/HSV/HSL/OKLCH editor (base colour),
  profile colors[] save + profile-load + engine-first restore,
  per-header configured/max LEDs + gated set-led-count (evidenced
  in Electron bridge + bundled engine), zone detail real data,
  firmware parse/display, Custom effect evidenced + gated (never
  gradient substitution), startup --minimised wired.
- Honesty: sleep copy corrected (re-detect on wake, no auto-reapply);
  PENDING CAPTURE grey zero-write; ASUS only VERIFIED.

## Tests (Linux contract checks, not Windows verification)
- tests/run_tests.py: 603 passed, 0 failed
- tools/validate.py: 0 failures

## Remaining / NOT VERIFIED
Windows compile, clean install, installer/updater execution, DPI
100-200%, multi-monitor, keyboard order, screen reader, tray/
startup runtime, animation smoothness, pixel-perfect overlay diff
(no Electron captures), real-light Apply, third header, EXPERIMENTAL
devices, MS68/Model O capture, Custom in real detect reply.
Mock approximations: hand-drawn icon geometry, blurred glow/shadow,
frozen preview frames, representative data. Mocks are NOT proof.
Next: owner PC dotnet publish, screenshots vs Electron, smoothness
verdict; differences close in Pass 5.
