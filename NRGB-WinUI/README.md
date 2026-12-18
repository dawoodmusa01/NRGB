# N/RGB — WinUI

GPL-3.0 · © Dawood Musa

Working version is **2.6** (Dawood, 2026-12-16). This is the clean
perfectly-working base; future upgrades build on this. Final version
will be decided when the project is perfectly ready.

The WinUI 3 track. It is separate from the Electron build and separate
from the Native (Direct3D 11) build. The design is the Electron design
as-is; behind it runs our own C++ **Neuro Engine**.

## What was fixed from the pasted script

1. Version 1.9 everywhere it belongs (Dawood, 2026-12-16; was 0.1).
2. The engine is our real `neuro-engine.exe`, copied beside the app with
   `device-database.json`. The script's stub backend (which detected
   nothing and refused every apply) is gone.
3. The wire protocol is the real one: flat line-JSON commands such as
   `{"cmd":"detect"}` and `{"cmd":"apply",...}` over stdin/stdout, one
   command at a time. The script invented an id/payload envelope the
   real engine does not speak.
4. Apply sends effect, colour, brightness, speed, channels and the
   Advanced Colour Engine fields. Success is only what the engine
   confirmed in `appliedChannels`; skipped channels leave the synced
   set, and a failed zone selection rolls back. No fake "Applied".
5. Real hardware only: zones come from the engine's detect result and
   only authorised channels can be selected.
6. Zone select applies immediately. Deselect restores the firmware
   rainbow. OFF is a real `effect:"off"` apply; ON reapplies the look.
7. EXPERIMENTAL, COMPATIBLE, DETECTED ONLY, PENDING CAPTURE and
   BLOCKED devices are zero-write. Only owner-verified ASUS TUF
   GAMING B850M-E WIFI ARGB operations may be written.
8. PENDING CAPTURE and BLOCKED drivers (including RAM and GPU paths)
   are shown with their reason and are never written to. No guessed
   packets, no other software's name anywhere in the code.
9. WPF-only `DropShadowEffect` and the missing `UniformGrid` namespace
   in the pasted script would not compile in WinUI 3; both are fixed.
10. Swatches and defaults match Electron exactly (`#A020F0`, the eight
    pure swatches, brightness 100, speed 50).

## Build (Windows)

Requires Visual Studio 2022 with the Windows App SDK workload, or the
.NET 8 SDK on Windows.

```powershell
dotnet publish NRGB.WinUI.csproj -c Release -r win-x64 --self-contained true
```

The publish folder contains `NRGB.exe`, `neuro-engine.exe`,
`device-database.json` and the Windows App SDK support files
(self-contained), so it opens on a PC without them installed. Expect
roughly 50–80 MB for the folder. Keep `neuro-engine.exe` and
`device-database.json` beside `NRGB.exe`.

## Honest status

- Written and validated on Linux: XAML/XML well-formed, protocol fields
  checked against the real engine, version/name checks pass
  (`tools/validate.py`).
- **Not yet compiled or run on Windows.** WinUI 3 cannot be built on
  this Linux machine (no .NET/Windows App SDK), so the first Windows
  build and the first run on the owner's PC still have to happen before
  anything is claimed as working.
- An installer is not in this stage yet. The box icon is wired for
  window/taskbar/tray.

## Layout fix pass (66 items, 14 December 2026)

Every page was compared against the approved Electron design and the
66 listed gaps (25 missing, 41 extra/wrong) were fixed in this track
only; Electron and the 3D Native track were not touched.

- Global: exact Electron tokens only (invented colours removed), Inter
  + JetBrains Mono bundled in `Assets/Fonts` (with licences),
  `RequestedTheme="Dark"` plus custom dark templates (slider, switch,
  combo, textbox, checkbox, expander), shadow/glow, hover/press
  states, page fade-up, narrow-window pill nav, minimum window size.
- Header/sidebar: Lighting enabled pill in the header right, animated
  sidebar preview that follows the effect and Advanced Colour values,
  "PREVIEW OF" caption left + gradient effect name right, sync count
  against total controllable channels, `ASUS only`.
- Splash: aurora + vignette, gradient logo, tracked tagline with side
  lines, one thin sine rainbow wave, LOADING 18px, real boot status
  with Retry on engine error, 3.5 s minimum + 500 ms fade.
- Home: pulse dot preview, three device cards with switches,
  Peripherals hub card, Quick lighting + Device Zones side by side,
  swatches hidden on Rainbow/Spectrum, switch zone rows, dismissible
  banner. Sync Center: 4 device rows, Profiles + Master effect side
  by side, save dialog with validation + overwrite confirmation,
  profile apply restores the look. Lighting Studio: only Effects +
  Advanced Colour cards, gradient preset bars + 2–8 stop editor,
  HEX/RGB/HSV/HSL/OKLCH readout, favourites/history/palettes,
  calibration, disabled Illumination Output with reason, sliders move
  the preview. Compatibility: Safe Mode banner on top, 2x2 detected
  grid, driver badge pills, EXPERIMENTAL zone picker + inline
  two-checkbox confirmation, collapsed Unsupported catalogue.
  Settings: all 6 preferences actually wired (startup verified by
  read-back, minimise to tray with tray icon, restore last effect,
  low CPU stepped preview, lights off on sleep, auto-profile
  switching), Device setup + Diagnostics cards. About: two cards,
  Publisher Musa01, real update check, Help card, rainbow strip.
- Dummy controls removed: Restore/Low CPU toggles, Studio colour
  sliders, sidebar preview and splash status are all real now.
  Non-authorised rows no longer look tappable.
- Nav icons are still Windows glyphs at 20px (not Lucide shapes);
  card hover-lift is on device cards/buttons, not every card.
- Still not compiled/run on Windows — first Windows build + owner PC
  test remain before any "working" claim. Mocks in `docs/mocks/` are
  renders of the design, not screenshots of a running app.

## Tests, audit, hardware matrix, release (14 December 2026)

- `tests/run_tests.py` — integration + UI regression +
  clean-install/startup-shutdown contract checks: **238 passed,
  0 failed** on Linux. `tools/validate.py`: 62 passed, 0 failures.
- `tests/windows-clean-install-check.ps1` — Windows publish-folder,
  first-start, shutdown and second-start checks. Written, **not yet
  run** (no Windows build exists yet).
- `docs/DEPENDENCY-LICENSE-AUDIT.md` — only two Microsoft packages,
  own engine/database/icon, OFL 1.5 fonts, GPL-3.0 project.
- `docs/HARDWARE-MATRIX.md` — only ASUS `0B05:19AF` VERIFIED;
  EXPERIMENTAL families confirmation-gated; PENDING CAPTURE and
  BLOCKED (RAM/GPU) never write.
- `docs/TEST-REPORT-2026-12-14.md` — what ran, what did not.
- Release ZIP is a source package with `RELEASE-MANIFEST.txt`
  (SHA-256 per file), not a compiled installer. First Windows build
  and owner PC test remain before any "working" claim.

## Ditto replica stage (15 December 2026)

Native equivalents of every CSS effect in the Electron design
(hue-shift animation, reflection mask, conic rainbow ring, gradient
text, steps() repaint cap, cubic-bezier fade-up), per-effect sidebar
preview shapes, outline nav icons, gradient-effect routing and
honesty-label fixes. Detail, effect-by-effect table and NOT VERIFIED
list: `docs/REPLICA-EFFECTS-2026-12-15.md`. Tests: 250 passed.
Windows compile and owner PC test still pending — not claimed working.

## Replica Pass 2 (15 December 2026)

Page-by-page Pass 2 against the Electron design (layout from the
screenshots/spec, completeness and honesty from the Electron code):
power pill in the title row with power icon, global banner area,
mobile nav icons, device accent bars/icon tiles, peripheral trio
tiles, zones icon rows, Studio preview + tab bar + exactly 4
gradient presets (Purple Haze, Ocean, Sunset, Forest), Compatibility catalogue/board
profiles/diagnostics, Settings Lighting profiles + Mouse & Keyboard
(MS68 / Model O class = PENDING CAPTURE, no switch, zero writes),
About Support / Controller rows (Version 0.1), exact splash
(aurora, thin rainbow wave, bold LOADING no dots, 3.5s minimum,
500ms fade, 1.7s staggered rise, error/Retry not delayed),
200ms ease-out `cubic-bezier(0,0,0.2,1)` transitions, amber
`#FBBF24`, reduced-motion respect. (Pass 2's radius table was
wrong; corrected in Pass 3.) Detail, animation mapping, radius table, conflicts and
NOT VERIFIED list: `docs/REPLICA-PASS2-2026-12-15.md`.

## Replica Pass 3 (15 December 2026)

Accent bar clipped inside the card (plain 3px + rounded-rect clip),
real outline Path icons everywhere (30 geometries in
`Styles/Icons.xaml`, no glyph font, proper cog/cable, Compatibility
tiles get device icons), radius sweep to Electron rounded-lg = 12,
text-overlap metrics (line heights, single-line trim, zones
MinHeight), smoother buttons (200ms ease-out state transitions,
hover glow, press scale, focus-ring offset, switch disabled 0.5),
Aurora/Plasma/Fire/Ocean as preview-only effects gated on backend
capability (labelled, Apply disabled, never substituted), profile
look-mirror parity between Sync and Settings, token verification
against Electron evidence, and version 0.1 (package `NRGB-NATIVE-COMPLETE.zip`). Detail:
`docs/REPLICA-PASS3-2026-12-15.md`.

Tests at Pass 3 integration: `tests/run_tests.py` 463 passed, 0 failed; `tools/validate.py` 81 passed, 0 failures (Linux contract checks; no Windows compile). Mocks are PIL renders labelled MOCK (not screenshots), regenerated
by `tools/make_mocks.py` at 1920x1200 in `docs/mocks/`.
Release package: `NRGB-NATIVE-COMPLETE.zip` (source package,
`RELEASE-MANIFEST.txt` with SHA-256 per file; not an installer).
Windows compile, clean install, real-light apply, pixel-perfect
match and animation smoothness remain NOT VERIFIED until the
owner's PC test.

## Ultimate slice 4 — inventory / parity / docs / tests / mocks audit (15 December 2026)

Read-mostly audit; no XAML/C#/Services/Pages/Styles/Controls edited.
Full inventory, feature-parity / visual / effect / hardware matrices,
icon-asset manifest, font/licence, architecture, safety model, schemas,
engine contract, build/release/install/test instructions,
limitations/blockers, control-by-control interaction inventory,
responsive/DPI audit (BLOCKED/NOT VERIFIED — never claimed tested),
performance audit (measured only), and cleanup audit (candidates listed,
nothing deleted):
`docs/ULTIMATE-SLICE4-INVENTORY-PARITY-AUDIT-2026-12-15.md`.

Statuses use IMPLEMENTED / PARTIAL / UI ONLY / MISSING / UNSUPPORTED /
BLOCKED / NOT VERIFIED from source evidence. Boundaries unchanged:
Native version 0.1, safety absolute, only ASUS `0B05:19AF` VERIFIED,
RAM/GPU BLOCKED, PENDING CAPTURE zero-write, clean-room, English.
`tests/run_tests.py` gained the additive `slice4-audit` group (state,
colour, effects, gradient, profiles, settings, migration, safety,
capability, engine, appliedChannels, selection, rollback, error,
lifecycle, path, update, UI contracts); no existing check weakened.
All 10 MOCK-labelled PNGs in `docs/mocks/` were regenerated with
`tools/make_mocks.py` — approximations of the design, not screenshots;
concurrent code slices may change UI after this audit, so regenerate
before any visual claim. Windows compile/run and owner-PC hardware
test remain NOT VERIFIED.

## Ultimate P1–P5 + release slice (15 December 2026)

Services/Models/docs only; Pages/MainWindow/Styles/Controls/
Views untouched (UI hooks flagged in the report). Unified
authoritative state snapshot, Retry Detection that preserves
selection/confirmed/draft/profiles/power/page with
disappeared zones kept selected-but-unavailable and explained,
one bounded serial operation queue for detect/apply/deselect/
auto-profile (queued cancel = zero writes; started command
awaited, never repeated), staged one-time startup restore,
confirmed-only last-look saving, strict HEX/RGB/HSV/HSL/OKLCH
colour input (alpha/out-of-range refused, previous colour
kept, gamut clipping reported), bounded draft undo/redo/reset,
profile rename/duplicate/favourite/import/export for the local
look document (invalid import writes nothing; no invented
engine commands), single-instance + navigation/window-state
contracts, tray lifecycle fix, VERIFIED identity gate in the
capability model, duplicate-key/oversize protocol rejection,
release configuration audit and an honest unsigned
per-user installer foundation in `installer/` (digest verified
before extraction, rollback kept, user data preserved, NOT RUN
on Windows). Detail: `docs/ULTIMATE-P1-P5-RELEASE-2026-12-15.md`,
`docs/PERFORMANCE-AUDIT-2026-12-15.md` (measured-only, no
invented Windows numbers), `docs/SECURITY-SAFETY-2026-12-15.md`,
`docs/BUILD-RELEASE-0.1.md`, `docs/LIMITATIONS-0.1.md`.
Acceptance gates 1–12 are recorded there with honest
PASS/FAIL/BLOCKED/NOT RUN/NOT VERIFIED statuses; Windows
compile/install/hardware remain BLOCKED/NOT RUN. Only ASUS
`0B05:19AF` is VERIFIED; version 0.1.
