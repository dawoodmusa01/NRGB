# N/RGB WinUI — Replica Pass 2 (15 December 2026)

GPL-3.0 · © Dawood Musa

> Pass 3 note: Native now carries no version number (ZERO rule,
> Dawood 2026-12-15). Version mentions below are historical Pass 2
> record, superseded; see REPLICA-PASS3-2026-12-15.md.

Pass 2 closes the remaining page-by-page differences against the
Electron design. Layout favours the Electron screenshots / design
structure spec; completeness and honesty favour the Electron code
(`secondary-pages.tsx`, `splash-screen.tsx`, `globals.css`,
`nrgb-data.ts`). Every target below was verified in the Electron
code before the WinUI side was changed. Mocks in `docs/mocks/` are
PIL renders labelled MOCK on each image — they are not screenshots
of a running app. Regenerate with `python3 tools/make_mocks.py`
(1920x1200, exact dark tokens).

Release package for this stage was the Stage 2 zip (superseded;
current package `NRGB-NATIVE-COMPLETE.zip`, no version in the name)
(source package with `RELEASE-MANIFEST.txt`, SHA-256 per file;
not a compiled installer).

## Chunk C scope (Sync Center, Settings, About, Splash, mocks/tests/docs)

### Settings — Lighting profiles + Mouse & Keyboard

Electron `SettingsPanel` order is Preferences, `ProfilesCard`,
Mouse & Keyboard. The screenshot's Device setup and Diagnostics
cards are kept beside Preferences; the two Electron cards are added
below, full width, with exact labels:

- **Lighting profiles**: `Profile name` input (max 80), `Save
  current`, `Refresh`, the selected-channel description with the
  automatic "last" profile note, per-profile `Apply` / `Delete`
  rows (`last` tagged `automatic`), two-step overwrite
  (`Profile "x" already exists. Press Save again to overwrite it.`)
  and two-step delete (`Click Delete again to confirm.`), exact
  empty/loading/error texts. Save/apply/delete go through the real
  backend profile store and report the engine's actual answer;
  only engine-confirmed channels become applied/selected. No
  guessed effect name: if the engine did not report the effect,
  saving is refused with the Electron message. Preferences rows now
  carry the exact Electron hints.
- **Mouse & Keyboard**: present devices only, exact empty text
  (`No mouse or keyboard detected by the Neuro Engine yet.`),
  category · note rows and status badge pills. MS68 / Model O class
  devices read **PENDING CAPTURE** (amber `#FBBF24`), get no switch
  and zero writes. A switch appears only when the engine verified
  control for every present peripheral and the grouped
  `peripherals` channel is controllable — detection alone is never
  labelled Active.

### About — Support / Controller rows

Screenshot two-card layout; content is the Electron `AboutPanel`:
exact paragraph, mono rows **Version 1.00**, **Support — ASUS
motherboards only**, **Controller — Detected / Not detected** (from
the real detect result; firmware shown only if the engine reports
it), then Publisher Musa01 and Licence `GPL-3.0 · © Dawood Musa`.
Help card is `Help & troubleshooting` with the six Electron items
verbatim. Update check remains a real release lookup.

### Sync Center — page-by-page diff

Electron `SyncCenter` is one `Lighting devices` card; the
screenshot/spec add Profiles + Master effect. Merged:

- Header row with **Select all supported** (refresh icon), disabled
  with the exact Electron reasons (`No supported devices detected`
  / `All supported devices are already selected`).
- Device rows: accent bar, icon tile, name, 9px status dot +
  Electron status label (`Synced` / `Partially synced` / `Off` /
  `Selected` / `Partially selected` / `Not selected`, earned only
  by backend-confirmed applies), honest badge pill, switch disabled
  when unsupported.
- Badges: **VERIFIED only for ASUS** (engine VERIFIED driver
  present), RAM `DETECTED ONLY` (switch always disabled, control
  blocked for safety), peripherals `PENDING CAPTURE` for MS68 /
  Model O class, otherwise `DETECTED ONLY` / `NOT VERIFIED`.
- Profiles rows (Apply, `last · automatic`, Save profile / Delete
  side by side, two-step delete confirm) and Master effect
  (preview strip, `X of Y synced`, Brightness/Speed sliders).
- The per-page banner is removed: the banner is global in the
  shell (Electron `app-shell`), shown in the global banner area
  under the title row.

### Splash — exact

Aurora radial gradients on `#05070F` (`#151C42 → #0A0F1F 52% →
#05070F`, violet `rgba(109,64,246,0.20)` glow), no box/panel/
border, gradient italic logo with muted slash and violet glow,
tagline 11px tracking `0.34em` with fading side lines, ONE thin
rainbow wave line (Electron `drawWaveLine` formula: three-sine
curve, slow breathing amplitude, spectrum stops exact, travelling
colours, halo pass + tapered white-lifted core, ends fade to
zero), bold `LOADING` 18px tracking `0.55em` with no dots, real
boot status (`Initializing Neuro Engine` → `Detecting hardware` →
`Preparing dashboard`) fading/rising 0.8s per change. Entrance
rise 1.6s staggered 0 / 0.35 / 0.7s (logo+tagline, wave, loading),
minimum visible 3.5s from first paint, then 500ms fade; longer
boot stays. Error shows `N/RGB could not start` + message + Retry
immediately — never delayed by the stagger or the minimum — with
the wave frozen. Reduced motion: no rise, static wave frame.

## Animation mapping (Electron value → WinUI value)

| Electron | WinUI |
|---|---|
| `transition … 200ms ease-out` (Tailwind ease-out = `cubic-bezier(0,0,0.2,1)`) | 200ms `DoubleAnimationUsingKeyFrames` with `KeySpline(0,0,0.2,1)` (hover/fade), button/switch templates |
| Switch knob `transition-transform duration-200 ease-out`, 44x24 pill, 16px knob | ToggleSwitch template 44x24, knob 16px, `Duration="0:0:0.2"` |
| Button hover border `primary/60` + accent bg, press `scale-95/0.98`, disabled `opacity-50` | Button template PointerOver/Pressed (scale 0.98)/Disabled (opacity 0.45–0.5) states |
| `focus-visible:ring-2 ring-ring` | Violet focus visual (`FocusVisualPrimaryBrush` = primary) on interactive controls |
| Page `fade-up 0.45s cubic-bezier(0.2,0.7,0.2,1)`, translateY 10px | Frame fade-up with `KeySpline(0.2,0.7,0.2,1)`, 450ms |
| Splash rise `1.6s cubic-bezier(0.2,0.7,0.2,1)`, translateY 14px, delays 0/0.35/0.7s | Same durations/delays/spline in `LoadingScreen` |
| Splash status `0.8s`, translateY 6px | Same |
| Splash leave `transition-opacity duration-500 ease-out`, min visible 3500ms | 500ms fade `KeySpline(0,0,0.2,1)`, 3500ms minimum |
| Status dot `soft-pulse 2s ease-out infinite` | Native pulse on active dots (shell/Home) |
| LED colour `transition 250ms ease-out`, rainbow/cycle no transition | Native strip repaint; exact colour, no transition on cycle effects |
| `prefers-reduced-motion: reduce` → animations off | `UISettings.AnimationsEnabled` checked before rise/fade/hover/wave animation |
| Hidden/minimised window pauses animations | Wave frame skipped while not visible; preview pacing in shell |

## Radius table

| Element | Electron | WinUI |
|---|---|---|
| Card (`rounded-xl`) | 12px | `GlowCardStyle` CornerRadius 12 |
| Secondary button / input / inner panel (`rounded-lg`) | 8px | CornerRadius 8 |
| Nav button | 8px | CornerRadius 8 |
| Badge / power pill / switch (`rounded-full`) | full | CornerRadius 999 (pill), switch 12 on 24px height |
| Icon tile | 8–12px | CornerRadius 8 (device rows) / 12 (trio tiles) |
| LED cell / rainbow strip | 4–12px | CornerRadius 3–12 by element |

Shadows/glow: Electron `shadow-card` (0 10px 30px -12px black 60%
+ 1px violet 4% ring) and `shadow-glow` (0 0 24px -4px violet 65%)
map to the 1px border + card colour with native ThemeShadow /
composition drop shadow where a receiver is known (active nav,
splash logo `drop-shadow(0 0 26px rgba(139,92,246,0.45))`).

## Spec-vs-code conflicts resolved

- **Sync Center profiles**: spec says "sync status, profiles";
  Electron code puts `ProfilesCard` in Settings, screenshot shows
  Profiles + Master effect on Sync. Resolution: Profiles exist in
  both places (Settings exact Electron card; Sync screenshot card),
  same backend store, no fake rows.
- **Settings cards**: screenshot shows Preferences / Device setup /
  Diagnostics; Electron code shows Preferences / Lighting profiles
  / Mouse & Keyboard. Resolution: all five cards, Electron order
  for its three, screenshot pair beside Preferences.
- **Preferences rows**: Electron code has 4 toggles with hints;
  screenshot has 6 labels. Resolution: 6 real wired rows, Electron
  hints on the shared four, screenshot label `Turn lights off on
  sleep` kept with the Electron hint.
- **About rows**: screenshot Version 1.0.0 / Publisher / Licence;
  Electron code Version / Support / Controller. Resolution: all
  five rows, version shown as **1.00**.
- **About help**: screenshot 3 short items; Electron code 6 exact
  items. Resolution: Electron six, verbatim.
- **Gradient presets**: earlier WinUI had 7 (incl. Aurora/Fire/
  Plasma); Electron has exactly 4 (Purple Haze, Ocean, Sunset,
  Forest). Resolution: 4 only, regression-tested absent.
- **Peripheral badge**: Electron badge for MS68/Model O class is
  DETECTED ONLY / UNSUPPORTED from status; the driver state is
  PENDING CAPTURE. Resolution: badge reads PENDING CAPTURE (amber),
  no switch, zero writes — the stricter honest label.
- **Power pill**: screenshot header strip vs Electron `PageHeader`
  title row. Resolution: title row, dot + label + power icon.
- **Banner**: per-page in earlier WinUI; global in Electron.
  Resolution: global banner area in the shell only.

## Remaining differences (known, not hidden)

- Nav/device icons are native outline paths approximating the
  Electron icon set, not the identical glyphs.
- Card hover-lift/glow is on interactive cards and buttons, not
  every card; shadow is an approximation of `shadow-card`.
- Profile save through the current engine service stores effect +
  colour + sliders; gradient stops for a custom look are restored
  from the local look mirror on Sync apply, not from the engine
  profile payload.
- Peripheral category in Settings is read from the device name
  (the WinUI detect model does not carry the category field);
  unknown devices read `Peripheral`.
- Controller firmware is not in the WinUI detect model, so About
  shows Detected / Not detected rather than a firmware string.
- Mocks are layout renders at 1.5x with system bold font for
  headings; they are not pixel-identical to a running build.

## NOT VERIFIED

- **Windows compile** — not built here (Linux, no Windows App SDK).
- **Clean install** on a real PC — publish folder, first run,
  tray/startup behaviour unverified.
- **Real-light apply** — no hardware write was performed or claimed
  in this pass; VERIFIED remains ASUS only, RAM/GPU blocked,
  PENDING CAPTURE zero writes.
- **Pixel-perfect match** to Electron and **animation smoothness**
  on a real display — both wait for Dawood's PC verdict.

## Tests

`tests/run_tests.py` Pass 2 group checks the intended final state
across all chunks (power pill location/icon, global banner, mobile
nav icons, accent bars, trio tiles, zones icon rows, Studio tab bar
+ 4 presets with Aurora/Fire/Plasma absent, Active gate string,
catalogue/board profiles/diagnostics, Settings profiles +
Mouse & Keyboard, About rows, animation durations/KeySpline, radii,
amber `#FBBF24`, 1920x1200 mocks, Stage2 zip name).
`tools/validate.py` additionally checks the mock generator, this
doc and mock dimensions. Exact counts from the final run are in
`README.md`; any Pass 2 failure at integration time is a pending
chunk item, not a pass.
