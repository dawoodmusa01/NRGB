# NRGB Native 0.1 — Visual Forensic Audit (2026-12-15)

Scope: sidebar inset fix (Dawood 18:15 PKT) + ULTIMATE VISUAL
FORENSIC AUDIT directive (18:16 PKT), integrated with the prior
icon / P1–P5 work. Correct systems were not rebuilt. Findings
below are only defects actually confirmed in source or mock;
nothing was invented to fill the register.

## Evidence measured

Electron reference (`argb-app-v1.1/electron-app`):
`components/nrgb/sidebar.tsx` — aside `w-[220px] p-5 gap-8
border-r`, sticky `top-10`, height `calc(100vh-2.5rem)`;
logo block `px-2 pt-2`; nav rows `h-11 px-3 gap-3` icon 20;
`app-shell.tsx` header `h-10`, main `max-w-6xl p-5 md:p-8`.
Electron source sidebar is flush-left; Dawood's latest explicit
correction (18:15) requires it inset from the corner, so Native
now floats the same 220 panel with a 12px inset. That override
is Dawood's, documented here, not claimed as Electron source.

## Defect register

| ID | Page/control | Location | Current (before) | Expected | Root cause | Severity | Correction | Regression | Verification |
|---|---|---|---|---|---|---|---|---|---|
| VF-01 | Shell sidebar | MainWindow.xaml SidebarBorder | Panel flush corner-to-corner, border right only | Inset floating panel, not merged with corner | Flush Border in 220 column | HIGH (visual) | Column 232 = 12 inset + 220 panel; Margin 12,12,0,12; CornerRadius 16; 1px border all round; inner padding Electron p-5 (20), logo panel x+28 | test_sidebar_inset (7 checks) | Mock Home read-back: inset + rounded corners visible. Windows NOT VERIFIED |
| VF-02 | Narrow top pill nav | MainWindow.xaml TopNavBorder | Flush top/sides, bottom border only | Same inset system as sidebar | Flush Border | MEDIUM (visual) | Margin 12,12,12,0; CornerRadius 16; full border | test_sidebar_inset | Source only; narrow Windows layout NOT VERIFIED |
| VF-03 | Home Device Zones row (mock) | tools/make_mocks.py device_zones | "Not selected" label collided with "LEDs" label | Fixed columns, no overlap | Status column 92 too narrow for dot+label | MEDIUM (mock-only; XAML uses Auto columns) | Status column widened to 112 | test_forensic_audit | Fresh Home mock read-back |
| VF-04 | Studio Reset engine chip | LightingStudioPage.xaml ResetColourButton | RotateCcw 14px, no tooltip/help text | 16–18px icon, scope explained | Chip built at 14px in slice G | LOW | Icon 16px, gap 8, ToolTip + AutomationProperties.HelpText stating scope/preservation/no hardware write | test_forensic_audit | Source + Studio mock |
| VF-05 | Studio preview modes | LedStripControl / Studio header | Classic only; no optional Advanced | Classic default + optional Advanced 2.5D illustration, labelled | Feature absent | ENHANCEMENT | LedStripControl.Advanced25D (PlaneProjection tilt, same draft/ColourEngine, no write); Studio toggle chip, Classic default, a11y name states software illustration | test_forensic_audit | Source only; Windows rendering NOT VERIFIED |
| VF-06 | Icon size audit evidence | tools/ | No contact sheet at production sizes | 14/16/18/20/24/32/40 sheet | Missing artefact | VISUAL ONLY | tools/make_icon_contact_sheet.py + docs/mocks/icon-contact-sheet.png | test_forensic_audit | Sheet generated + read |

## Audited, no defect found (source-confirmed)

- Icon registry: 46 PathGeometry resources in Styles/Icons.xaml,
  mirrored in Pages/PageHelpers.cs (drift checks in test suite);
  24-unit grid, Canvas+Viewbox wrappers, round caps/joins.
  Recreated geometry is never claimed as original Lucide SVG.
- Reset scope: ResetColour_Click resets only hue shift,
  saturation, lightness, gamma, RGB gains; base colour, gradient
  stops, effect, brightness/speed preserved; no hardware write;
  SyncFromState + NotifyLocal update sliders/previews.
- Status consistency: power state machine, appliedChannels-only
  success, Safe Mode banner, preview caption draft-vs-confirmed
  separation (prior slices, tests retained).
- Live preview: 36 cells, reflection fade, ~60fps cap / 15fps
  Low CPU, reduced-motion freeze, unload unsubscribe, static
  frames repaint only on visible change.
- Animation timings: hover 140 / press 100 / toggle 180 /
  card 180 / page 220 / expand 200 tokens in Styles/Colors.xaml.

## Follow-up corrections in the current implementation pass

- Reset control wording corrected from "Reset engine" to
  "Reset adjustments"; its accessible name/help text now describes
  the exact fields reset and preserved.
- Power OFF now enters the shared OperationQueue used by detect,
  Apply, restore and profile operations. Queue-full/cancel-before-start
  are surfaced without issuing a hardware write. The core rechecks
  power/apply state after acquiring the queue.
- The advanced preview remains a perspective-based 2.5D software
  illustration using PlaneProjection, not a true 3D model. It is not
  being represented as true 3D or verified as such.

## NOT VERIFIED / BLOCKED

Windows compile/run, DPI 100–200%, multi-monitor, high contrast,
screen reader, animation smoothness, Advanced 2.5D rendering,
real-light Apply from WinUI: NOT RUN / NOT VERIFIED on this
Linux VM. Mocks are renders, not screenshots. Pixel-perfect
overlay BLOCKED (no Electron screenshots). Performance numbers
not invented; no new measurement taken this pass.
