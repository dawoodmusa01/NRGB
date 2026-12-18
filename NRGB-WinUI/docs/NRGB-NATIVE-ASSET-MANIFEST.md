# N/RGB Native — Asset Manifest (2026-12-15)

Electron trees audited READ ONLY: `~/workspace/nrgb-electron/project/`
(actual UI source), `~/workspace/argb-app/`, `~/workspace/argb-app-v1.1/`.
Hashes are SHA-256 (first 16 hex shown; full hash reproducible with
`sha256sum <path>`).

## Finding first: there is no Geist, no SVG logo, no image assets in production

- Fonts: `app/layout.tsx` loads **Inter** (`--font-sans`) + **JetBrains
  Mono** (`--font-mono`) via `next/font/google`. Zero Geist references in
  app/components/package.json. Geist 14px/1.5 is a reference only and
  loses to production computed styles per the master command. Native
  already bundles Inter + JetBrains Mono — correct, unchanged. No
  download was made or needed.
- Logo: no SVG/PNG logo in the Electron source (zero `.svg`, zero raster
  images under `app/`+`components/`). The logo is a **text wordmark**
  (`components/nrgb/primitives.tsx` `Logo`): `font-black italic
  tracking-tight`, N in primary, `/` in muted-foreground, RGB in
  foreground. There is **no 28x28 purple rounded-8 block** in production;
  that reference is rejected on evidence. Splash variant: gradient N
  (`#c4b5fd` -> primary -> primary-strong, bg-clip-text), slash
  muted/70, drop-shadow `0 0 26px rgba(139,92,246,0.45)`, text-7xl/8xl.
- Icons: `lucide-react@0.446.0` (ISC licence, Feather MIT portions),
  stroke icons on a 24 grid, default strokeWidth 2. Names used in
  production: RefreshCw, ShieldAlert, X, Heart, History, Palette,
  SlidersHorizontal, Info, Layers, Check, ChevronDown, Activity, Gauge,
  Plus, Sun, WandSparkles, Power, Headphones, Keyboard, Mouse, Cable,
  Cpu, Fan, House, MemoryStick, RectangleHorizontal, Settings,
  ShieldCheck. Native `Styles/Icons.xaml` has 30 clean-room Path
  geometries covering all of these (House->IconHome, RefreshCw->
  IconRefresh/IconSync, Settings=cog->IconSettings, Cable->IconCable);
  IconZap is defined but unused in XAML (kept, harmless). Geometries are
  original redraws on the same 24 grid, not copied Lucide path data.
- Splash/animation: canvas-drawn single rainbow wave
  (`components/nrgb/splash-screen.tsx`, 10-stop SPECTRUM, tapered core +
  halo, reduced-motion = frozen frame at t=2.4) and CSS keyframes in
  `app/globals.css` (hue-flow, led-breathe, soft-pulse, fade-up 0.45s,
  preview-*, comet; all disabled under `prefers-reduced-motion`).
  No Lottie/GIF/video assets exist.
- Built font subsets: 13 hashed `.woff2` files under
  `out/_next/static/media/` (Next.js Inter/JetBrains Mono subsets,
  build output — not source, not reused; Native bundles full TTFs).

## Inventory

| Path | Size | SHA-256 (16) | Type / dimensions | Usage | Native reuse |
|---|---|---|---|---|---|
| `nrgb-electron/project/build/icon.ico` | 40798 B | `677f91da0fa17079` | ICO, 7 sizes 16-256 | Electron app icon | YES — byte-identical copy at `NRGB-WinUI/Assets/icon.ico` (same hash) |
| `nrgb-electron/project/build/icon.png` | 46085 B | `ebf2e00df6b73efe` | PNG 512x512 | icon source | Reference only |
| `nrgb-electron/project/build/icon-1024.png` | 111985 B | `33f5aa8f5b85d9be` | PNG 1024x1024 | icon source | Reference only |
| `nrgb-electron/project/build/make-icon.py` | 1798 B | `3fbcbd80bbcaa5aa` | script | icon generator | Reference only |
| `argb-app/assets/nrgb-logo.png` | 22488 B | `52cd0ac05982e452` | PNG 1024x1024 | legacy logo | NO — superseded by text wordmark |
| `argb-app/assets/nrgb.ico` | 38265 B | `50375430884e604c` | ICO | legacy icon | NO |
| `NRGB-WinUI/Assets/icon.ico` | 40798 B | `677f91da0fa17079` | ICO, 7 sizes | Native app icon | Bundled |
| `NRGB-WinUI/Assets/Fonts/InterVariable.ttf` | 879708 B | `4989b125924991b9` | TTF variable, family "Inter Variable" | UI font (production Inter) | Bundled, SIL OFL 1.1 (`Inter-LICENSE.txt` alongside) |
| `NRGB-WinUI/Assets/Fonts/InterVariable-Italic.ttf` | 910252 B | `d6f1f6a172d9e588` | TTF variable italic | Logo wordmark (font-black italic) | Bundled, SIL OFL 1.1 |
| `NRGB-WinUI/Assets/Fonts/JetBrainsMono.ttf` | 303144 B | `662a196d58f1183b` | TTF variable, family "JetBrains Mono" | Mono/numbers (production JetBrains Mono) | Bundled, SIL OFL 1.1 (`JetBrainsMono-LICENSE.txt` alongside) |

Licences verified from the bundled licence files themselves (Inter:
Copyright 2016 The Inter Project Authors, OFL 1.1; JetBrains Mono:
Copyright 2020 The JetBrains Mono Project Authors, OFL 1.1). Both permit
bundling/redistribution with the licence text, which ships in
`Assets/Fonts/` and is copied by the csproj. Geist licence check: not
applicable — Geist is not used in production and was not adopted.
