# N/RGB WinUI — ditto replica stage, 15 December 2026

GPL-3.0 · © Dawood Musa

Dawood's instruction: ditto replica, A to Z, of the Electron design in
Native WinUI — every page, card, button, toggle, label, colour,
spacing, animation and splash exactly as-is, no web languages in the
UI, no permission stops inside this scope. This stage does not claim
100% yet: page mocks must match and the Windows build + owner PC test
are still pending (see NOT VERIFIED below).

## CSS effects: present in Electron? native equivalent?

Verified against the Electron reference (`app/globals.css`,
`components/nrgb/led-preview.tsx`, `splash-screen.tsx`):

| CSS effect | In Electron? | Native WinUI equivalent | Status |
|---|---|---|---|
| `@property --hue-shift` animation | Yes — hue-flow keyframes drive rainbow/cycle/wave LED colours | Per-frame hue computation in `Controls/LedStripControl.xaml.cs` (`Hsl(i*10 - phase*360, ...)`) | Implemented |
| `mask-image` reflection fade | Yes — `.led-reflection` scaleY(-1), opacity .3, linear mask | `OpacityMask` linear gradient + opacity 0.3 in `Controls/LedStripControl.xaml` | Implemented |
| `conic-gradient` rainbow ring | Yes — `.rainbow-ring`, sidebar Spectrum Cycle preview + effect select | 48 coloured arc segments (`ArcSegment`) rotating, `Controls/SidebarPreviewControl.cs` | Implemented |
| `background-clip:text` gradient text | Yes — sidebar preview name, splash logo | `LinearGradientBrush` as TextBlock `Foreground` (`PreviewNameGradient`, `LogoGradient`) | Implemented |
| `hsl shorter-hue` gradients | **No** — not present in the Electron reference | Nothing to replicate; gradient stops interpolate in RGB like the CSS default | N/A |
| `steps()` timing | Yes — preview repaint cap 30 fps, 15 fps Low CPU | Repaint cap in `SidebarPreviewControl` (33 ms / 66 ms) and Low CPU cap in `LedStripControl` | Implemented |
| `animate-fade-up` cubic-bezier(0.2,0.7,0.2,1) | Yes — page change + splash rise | `SplineDoubleKeyFrame` with `KeySpline(0.2,0.7,0.2,1)`, 0.45 s, translateY 10 px (`MainWindow.xaml.cs`, `Views/LoadingScreen.xaml.cs`) | Implemented |

Win2D was not added: Composition/XAML equivalents cover every effect
above without a new dependency, keeping the app light. If a future
page mock shows a mismatch these cannot close, Win2D is the next step.

## Other fixes this stage

- Sidebar preview now keeps each effect's own shape (rainbow gradient
  block, conic ring, solid, breathing pulse, flowing stops, stepping
  blocks, comet) instead of a compact LED strip.
- Nav icons are native outline paths matching the Electron icon
  shapes (house, refresh, palette, shield-check, gear, info), not
  Windows glyphs.
- Gradient / Custom Rainbow / Multi-colour from the dropdown now send
  their stops through custom-apply, like Electron; gated on the
  engine reporting the gradient effect.
- No guessed effect name is ever sent when the engine reported no
  effect list.
- Sync Center shows VERIFIED only when the engine reports a VERIFIED
  driver present (only ASUS). Peripherals detection is labelled
  "Detected", never "Active" — keyboard/mouse drivers remain
  EXPERIMENTAL-gated or PENDING CAPTURE (Bloody MS68, Glorious
  Model O), zero writes without capture + owner-present confirmation.
- New Aurora / Fire / Plasma gradient presets in Lighting Studio,
  sent through the existing custom-apply path (motion is the
  engine's gradient effect; no separate algorithm is claimed).

## Tests observed this stage

- `python3 tests/run_tests.py` — **250 passed, 0 failed**
  (238 previous + 12 replica-stage checks).
- `python3 tools/validate.py` — **0 failures**.
- Mocks refreshed in `docs/mocks/` and copied out as
  `NRGB-WinUI-<Page>.png`, each labelled MOCK. They are design
  renders, not screenshots of a running app.

## NOT VERIFIED

- Windows compile (WinUI 3 cannot build on this Linux machine),
  clean install, first run, tray/startup on a real PC.
- Real-light Apply from the WinUI shell on the owner's PC; third
  ASUS header; streamed-effect smoothness.
- Pixel-perfect match: mocks are close renders; the owner's PC
  screenshot comparison is the proof, not this document.
- EXPERIMENTAL drivers on their exact devices; MS68 / Model O
  capture; RAM/GPU remain blocked by design.

## Next step (owner PC)

Build on Windows (Visual Studio 2022 + Windows App SDK, or .NET 8):
`dotnet publish NRGB.WinUI.csproj -c Release -r win-x64 --self-contained true`,
run `tests/windows-clean-install-check.ps1` against the publish
folder, then screenshot each page beside the Electron build and send
the differences back for the next replica pass.

## Remaining known differences (next replica passes)

Page-by-page audit against the Electron components also found, and
this stage did not yet close: power pill position/icon, global banner
on all pages, mobile pill-nav icons/scrolling, device-card icon tiles
and accent bars, peripheral hub tiles/chips/Apply colour, Device
Zones icon rows, Studio LED preview + zones column and tab bar,
Compatibility board-profile/vendor-adapter/diagnostics cards,
Settings profiles + Mouse & Keyboard cards, About Support/Controller
rows. Several of these conflict between the approved design spec and
the component code; they will be closed page by page against
Dawood's PC screenshots, not guessed. Subtitles, accent token,
splash initial status and sidebar caption were aligned this stage.
