# NRGB Native 0.1 — Advanced UI/UX Refinement (2026-12-15)

## Shield icon system
- ShieldCheck / ShieldAlert redesigned: one identical smooth,
  symmetrical shield outer (rounded shoulders, curved sides,
  rounded bottom point), 24-unit grid, consistent stroke.
- ShieldCheck: large optically centred positive check
  (8,12.5)-(10.8,15.3)-(16.2,9.4), clear wall spacing.
  Verified/healthy/success/protected only (Compatibility nav).
- ShieldAlert: centred stem+dot. Warning/conflict/blocked only
  (global Safe Mode banner). Never cross-used.
- Mock generator draws the same smooth cubic shield outline.

## Icon system
- 36/36 icons mirrored exactly between Styles/Icons.xaml and
  Pages/PageHelpers.cs (script-verified, zero coordinate drift,
  zero renderer-rescaled arcs). Fan drift, six missing mirrors,
  mouse-wheel/heart arc bulges, Refresh/Sync overlapping circles,
  History centre, rounded hardware corners fixed.
- Electron icon extraction (lucide-react 0.446.0) reconciled in
  Assets/ICON-MANIFEST.md: adopted/confirmed, ui-only rejected,
  V1.1 extras kept, ISC licence noted, no code/assets copied.

## ASRock catalogue alignment
- Root cause: per-row Star+Auto columns made badge position
  depend on badge length. Now one shared Grid system: star text
  (MinWidth 0, wraps) + fixed 168-unit badge column, 16 spacing,
  72 min row height, pill top-aligned with title first line,
  pill text wraps inside the column. Same for board profiles and
  vendor adapters; manufacturer-prefix de-duplication; catalogue
  header Star+Auto with wrapping title. No per-board offsets.
- ASRock stays DETECTED ONLY / NOT VERIFIED, grey pill, no
  Apply/command path in catalogue rows.

## Animations / live feedback
- Timings retuned to spec bands (hover 120-160, toggle 180,
  card 160-200, page 220, expand 200, status 200), ease-out
  entrances, no overshoot. Page transition cancellable, starts
  from current opacity/offset, no blank frame/double animation,
  reduced-motion settles instantly at final state.
- Banner fade-up once per new banner; hub expand 200ms;
  Sync/Home/Studio/Settings feedback audited (see completion
  report). No false success; appliedChannels is the only proof.

## Verification
- Linux contract tests + validate: see completion report counts.
- Windows compile/run, DPI/resolutions, smoothness, real
  screenshots: NOT VERIFIED / BLOCKED (no Windows here).
  Mocks are labelled MOCK, not proof.
