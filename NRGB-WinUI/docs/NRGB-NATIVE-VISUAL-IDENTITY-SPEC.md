# N/RGB Native — Visual Identity Spec (2026-12-15)

Rule applied throughout: **production Electron computed styles win**
over the initial reference, the refinement reference, and any pasted
spec. Evidence: `nrgb-electron/project/app/globals.css` (:root tokens),
`app/layout.tsx` (fonts), `tailwind.config.ts`, `components/nrgb/*.tsx`.

## Token decision table

| Token | Initial ref | Refinement ref | Production (wins) | Native `Styles/Colors.xaml` |
|---|---|---|---|---|
| bg | #0A0F1F | — | #0A0F1F (10 15 31) | BgBrush #0A0F1F |
| surface/card | #111834 | #11182D | #111834 (17 24 52) | CardBrush #111834 |
| sidebar | — | — | #0D1328 (13 19 40) | SidebarBrush #0D1328 |
| popover | — | — | #151D40 (21 29 64) | PopoverBrush #151D40 |
| secondary/muted bg | — | — | #1A2247 (26 34 71) | SecondaryBrush #1A2247 |
| accent bg | — | — | #19214A (25 33 74) | AccentBrush #19214A |
| line/border | #1D2547 | #26314F | #2A2F5A (42 47 90) | BorderBrush #2A2F5A |
| text | #E7E9F4 | — | #F4F5FF (244 245 255) | TextBrush #F4F5FF |
| muted text | #8890B0 | #9AA5C2 | #8A90B5 (138 144 181) | MutedBrush #8A90B5 |
| accent/primary | #8B5CF6 | #8B78FF | #8B5CF6 (139 92 246) | PrimaryBrush #8B5CF6 |
| primary-strong | — | — | #6A3CF0 (106 60 240) | PrimaryStrongBrush #6A3CF0 |
| success / destructive | — | — | #22C55E / #EF4444 | SuccessBrush / DangerBrush |
| radius | 14 | 16 (card 15 panel 16) | --radius 1rem=16; lg=12, md=8, sm=4; cards use rounded-xl=12, controls rounded-lg=8 | CardRadius 12, ControlRadius 8 (new tokens) |
| splash bg | — | — | #05070F + aurora radial rgba(109,64,246,.20) over #151C42->#0A0F1F->#05070F | SplashBgBrush #05070F (aurora in LoadingScreen) |

Scattered hardcodes removed this pass: HomePage border hex (x4) and
Controls.xaml animation/brush hex now reference new `BorderColor` /
`SecondaryColor` / `PrimaryColor` colour tokens. Remaining literals:
`App.xaml` system-theme overrides (must stay literal — they replace
theme keys before merged dictionaries resolve; documented in
Colors.xaml), rainbow/gradient stops (spectrum data, not theme tokens),
LoadingScreen aurora stops (splash-only gradient data).

## Typography

Production: Inter (UI) + JetBrains Mono (mono), antialiased, dark.
Body text in production is Tailwind text-sm (14px) in most rows,
text-xs 12px secondary, nav text-[15px], page titles text-4xl-ish.
Native: bundled Inter Variable + Inter Variable Italic + JetBrains
Mono via `Styles/Typography.xaml` (AppFont/LogoFont/MonoFont), OFL 1.1
licences bundled. Geist/Geist Mono: **not production, not adopted**
(see asset manifest). No Inter/Segoe/Arial substitution issue: Inter
IS the production font; Segoe appears only as a fallback after the
bundled font in the FontFamily list. Weights: wordmark Black (900)
italic; nav active Medium; titles Bold. This pass fixed the logo slash
from SemiBold to Black in sidebar, top nav and splash — production
`font-black` applies to the whole wordmark span including `/`.

## Logo / wordmark (exact production form)

Text only, no block, no image: `N` primary #8B5CF6, `/` muted #8A90B5,
`RGB` foreground #F4F5FF; Inter Black italic, tracking-tight.
Sidebar 36px (text-4xl) + tagline "Unified lighting control" 12px
muted; mobile/top nav 24px (text-2xl); splash 88px (text-8xl) with
gradient N (#C4B5FD -> #8B5CF6 -> #6A3CF0), slash muted at 0.7 opacity,
purple drop-shadow glow. Native matches (LogoGradient, MutedBrush,
SplashMutedBrush + Opacity 0.7). The 28x28 purple rounded-8 block from
the reference does not exist in production and was not created.

## Dimensions (production evidence vs reference)

| Element | Reference | Production | Native |
|---|---|---|---|
| Sidebar width | 220 | 220 (`w-[220px]`, p-5) | 220 ✓ |
| Nav icon | 18 | 20 (`h-5 w-5`); mobile 16 | 20 / 16 ✓ |
| Nav item height | — | 44 (`h-11`), radius 8, text 15px, gap 12 | 44 ✓ |
| Toggle | 38x22 thumb 16 | 44x24 (`h-6 w-11`) thumb 16, travel x4->24 | 44x24 thumb 16 ✓ |
| Swatch | 28 | 24 (`h-6 w-6` history/favourites); colour picker circle 36 (`h-9 w-9`) | matches production sizes |
| Slider | track 6 thumb 16 | track 6, thumb 18, hover scale 1.12, ring primary/25 | track 6 thumb 18 ✓ |
| Device icon | container 36 icon 18 | card icon 40; tiles 44/40 with 24/20 icon; zone tile 36 with 20 icon (Pass 3 audit) | as Pass 3 ✓ |
| Card | radius 15/16 | rounded-xl = 12, padding 20/24, shadow-card | radius 12 ✓ |
| Status dot | — | 9px, soft-pulse when active | 9px ✓ |

Dimension tokens now centralised in Colors.xaml (SidebarWidth,
NavIconSize, NavItemHeight, ToggleWidth/Height/ThumbSize, SwatchSize,
SliderTrackHeight/ThumbSize, CardRadius, ControlRadius) with the
production values above.

## Splash + animation

One thin rainbow wave line only: 10-stop spectrum (red #FF3B30 ->
hot pink #FF2E88), tapered alpha/thickness to zero at both ends, halo
pass + bright core, slow breathing amplitude, colours travelling
along the line; logo above, bold LOADING (tracking 0.55em, no dots)
+ genuine status below; error state with Retry. Reduced motion:
Electron freezes the wave at t=2.4 and disables rise/status/LED
animations. Native LoadingScreen mirrors this (Pass 3 transitions
kept; reduced-motion handling in code — Windows verification pending,
see comparison doc). Page fade-up 0.45s cubic-bezier(0.2,0.7,0.2,1);
control transitions 200ms ease-out; press scale 0.98 (documented
deviation, Pass 3).

## Boundaries held

Native ZERO: no version number anywhere in the visual layer. No fake
Apply. ASUS only VERIFIED; PENDING CAPTURE zero-write. No colour sent
to any PC in this work. No GitHub. Clean-room icons; OFL font
attribution bundled; Lucide ISC noted in the asset manifest.
