# N/RGB Native WinUI — Replica Pass 3 Audit (read-only)

Snapshot: 15 December 2026, ~16:49 PKT. No XAML/C#/mock code was edited
for this audit. Values below are copied from the files cited; anything
not found in source is marked NOT FOUND. Windows rendering behaviour
(WinUI clipping, shadow shape) is NOT VERIFIED on a real PC — where it
matters it is labelled as a risk, not a fact.

## 0. Reference-path discrepancy (read first)

The task named `~/workspace/argb-app/` as the Electron reference. That
tree contains **no Electron UI source**: no `.tsx`, no `globals.css`,
no `nrgb-data.ts` (it is the C++/backend tree). The Electron design
source that Pass 2 itself cites (`secondary-pages.tsx`,
`splash-screen.tsx`, `globals.css`, `nrgb-data.ts` —
`docs/REPLICA-PASS2-2026-12-15.md:6-10`) lives at
`~/workspace/nrgb-electron/project/`. All "Electron" citations below are
that tree, abbreviated `E/`; WinUI citations are `~/workspace/NRGB-WinUI/`,
abbreviated `W/`. If `argb-app` was meant literally, the Electron icon/
animation inventory is NOT FOUND there and this audit's Electron side
must be re-pointed.

Version rule applied in §6 (Dawood, 2026-12-15): Native stays at ZERO —
no version display in Native UI/docs/mocks; package renamed
`NRGB-WinUI-Native-Stage3.zip`. Electron V1.1 is separate and untouched.

---

## 1. Icon inventory

Electron icons are all Lucide (`lucide-react`), default strokeWidth 2
unless `strokeWidth={1.5}` is written. WinUI has **no icon font of its
own**: icons are hand-drawn `Path` geometry on a 24-unit grid inside a
`Viewbox` (so stroke scales with size, like SVG), plus 9 Segoe Fluent
`FontIcon` glyphs. Shared Path geometry lives in
`W/Pages/PageHelpers.cs:55-99` (`CpuIcon`, `CableIcon`, `MemoryIcon`,
`FanIcon`, `KeyboardIcon`, `MouseIcon`, `HeadphonesIcon`, `RefreshIcon`,
`PaletteIcon`, `InfoIcon`, `LayersIcon`); nav/power/banner paths are
inlined in `W/MainWindow.xaml`. There is no `PathIcon`/`SymbolIcon`
anywhere (grep: 0 hits).

### 1.1 Navigation / shell / banner / power

| Element | Electron (Lucide, size, stroke) | WinUI current | Gap |
|---|---|---|---|
| Nav Home | `House` 20px (`E/lib/nrgb-data.ts:33`, `E/components/nrgb/sidebar.tsx:56`); mobile 16px (`sidebar.tsx:105`) | Path house+door, Viewbox 20 / top-nav 16, stroke 2 (`W/MainWindow.xaml:65,173`) | Approximation: roof/walls/door proportions differ from Lucide House; size/stroke match |
| Nav Sync Center | `RefreshCw` 20/16 (`nrgb-data.ts:34`) | Two-arc refresh Path 20/16 stroke 2 (`MainWindow.xaml:71,179`) | Close approximation |
| Nav Lighting Studio | `Palette` 20/16 (`nrgb-data.ts:35`) | Palette Path, 3 dot marks, 20/16 stroke 2 (`MainWindow.xaml:77,185`) | Approximation: Lucide Palette has more/larger paint dots and a thumb hole shape |
| Nav Compatibility | `ShieldCheck` 20/16 (`nrgb-data.ts:36`) | Shield+check Path 20/16 stroke 2 (`MainWindow.xaml:83,191`) | Close approximation |
| Nav Settings | `Settings` (cog) 20/16 (`nrgb-data.ts:37`) | Circle + 8 straight spokes Path 20/16 stroke 2 (`MainWindow.xaml:89,197`) | **Wrong shape**: reads as sun/asterisk, not a cog — Lucide Settings has toothed gear outline. Biggest nav gap |
| Nav About | `Info` 20/16 (`nrgb-data.ts:38`) | Circle + i Path 20/16 stroke 2 (`MainWindow.xaml:95,203`) | Close |
| Banner icon | `ShieldAlert` 20px primary (`E/components/nrgb/app-shell.tsx:1279`) | Shield + "!" Path 20 stroke 2 primary (`MainWindow.xaml:280`) | Close approximation |
| Banner dismiss | `X` 16px in 40×40 bordered rounded-lg button (`app-shell.tsx:1295`) | X Path 16 stroke 2, 40×40, CornerRadius **8** (`MainWindow.xaml:299`, button ~:294) | Icon close; radius wrong (Electron rounded-lg = 12, see §3.3) |
| Banner retry | `RefreshCw` 16px primary (`app-shell.tsx:1305`) | Single-arc refresh Path 16 stroke 2 primary (`MainWindow.xaml:310`) | Half of RefreshCw (one arc+arrowhead, not two) |
| Power pill | `Power` 16px in 32px circle; 8px dot, green glow `shadow-[0_0_8px_var(--success)]` (`E/components/nrgb/page-header.tsx:59,47`) | Power Path 16 stroke 2 in 32 circle r16; dot 8 + 16px `Success40Brush` ellipse Margin=-4 (`MainWindow.xaml:239-249`) | Icon close; glow is a hard-edged translucent disc, not a blurred shadow — visible ring risk |
| Title accent bar | `w-1` (4px) rounded-full, `shadow-glow` (`page-header.tsx:23-26`) | Width 4 CornerRadius 2, violet Composition drop shadow blur 20 opacity .65 (`MainWindow.xaml:219`, `MainWindow.xaml.cs:139-153`) | Close; blur 20 vs Electron glow 24px/-4 spread (§3) |

### 1.2 Device cards (Home) and Sync rows

Electron device→icon mapping is data-driven (`E/lib/nrgb-data.ts`):
Motherboard=`Cpu` (:1081), ARGB Headers=`Cable` (:1095), RAM=
`MemoryStick` (:1112), Peripherals=`Keyboard` (:1128); detecting state
same four (:925-928). Home card icon is bare 40px stroke 1.5, primary
if supported else muted (`E/components/nrgb/device-cards.tsx:58-65`).
Sync row icon is bare **32px** stroke 1.5, no tile, no accent bar, no
badge (`E/components/nrgb/secondary-pages.tsx:77-84`).

| Element | Electron | WinUI current | Gap |
|---|---|---|---|
| Motherboard card | `Cpu` 40 s1.5 | Path chip+inner square+3 pins/side, Viewbox 40 s1.5 (`W/Pages/HomePage.xaml:58`) | Approximation (pin count/placement differ) |
| ARGB card | `Cable` 40 s1.5 | **Plug** Path (two prongs + U body + stem) 40 s1.5 (`HomePage.xaml:101`) | **Wrong metaphor**: Lucide Cable is a cable with two connector ends; WinUI draws a mains plug |
| RAM card | `MemoryStick` 40 s1.5 | Rectangle + 4 pins + 4 dot marks 40 s1.5 (`HomePage.xaml:144`) | Approximation; dot row not in Lucide MemoryStick |
| Sync Motherboard/ARGB/RAM/Peripherals | `Cpu`/`Cable`/`MemoryStick`/`Keyboard` bare 32 s1.5 | 44×44 tile CornerRadius 8 + Viewbox **26** s1.5 Path + 4px accent bar + badge pill (`W/Pages/SyncCenterPage.xaml:47-66,107-126,166-185,225-244`) | **Layout invention vs Electron code** (tile/accent/badge absent in Electron; Pass 2 merged a screenshot spec — §4). Icon 26≠32, tile radius 8 (Electron has no tile; rounded-lg would be 12). RAM/Peripherals Path geometry also differs from Home versions (no dot marks, wider rect) — same device, two different icons in one app |
| Sync "Select all supported" | `RefreshCw` 16 primary (`secondary-pages.tsx:67`) | Segoe `FontIcon` glyph **E72C** (Refresh) 14px primary (`SyncCenterPage.xaml:30`) | Glyph font, not Lucide shape; 14≠16 |
| Compatibility refresh buttons | `RefreshCw` 16 primary (`secondary-pages.tsx:911` + secondary button class :35) | Segoe E72C 14px ×2 (`W/Pages/CompatibilityPage.xaml:45,273`) | Same glyph/size gap |
| Compatibility header icon | NOT FOUND in Electron compat code (no header icon; rows are text+badge, `secondary-pages.tsx:103-118`) | Shield-alert Path 20 (`CompatibilityPage.xaml:25`) | WinUI-only addition |
| Catalogue chevron | Electron: NOT FOUND (no catalogue expander icon in `secondary-pages.tsx`) | Segoe E70D/E70E chevron, swapped in code (`CompatibilityPage.xaml:246`, `.xaml.cs:708`) | WinUI-only; glyph not Path |

### 1.3 Peripherals (hub trio, rows, Settings)

Electron: trio Keyboard/Mouse/Headphones 24px s1.5 in 44×44
rounded-xl tiles (`E/components/nrgb/peripheral-hub.tsx:43-47,136-143`);
peripheral row icon 24 s1.5 in 40×40 rounded-xl tile (:246);
category icons Keyboard/Mouse/Headphones/**RectangleHorizontal**
(mousepad)/Keyboard fallback (`nrgb-data.ts:844-850`); chevron
`ChevronDown` 16 in 36 circle (:186); sync tile `RefreshCw` 20 s1.5
in 40 tile (:212); Apply colour `Palette` 16 (:293-300). Settings
Mouse & Keyboard row icon bare 32 s1.5 (`secondary-pages.tsx:1054-1060`).

| Element | WinUI current | Gap |
|---|---|---|
| Trio tiles | 44×44 r12, Path icons 24 s1.5 (`HomePage.xaml:204-240`) | Size/radius match; geometry approximations (keyboard: 4 dot keys + spacebar only; mouse/headphones simplified) |
| Hub chevron | Path chevron 16 s2 in 36 circle r18 (`HomePage.xaml:269`) | Close; rotation animated in code (Electron `rotate-180` 300ms, `peripheral-hub.tsx:182-185`) |
| Sync tile icon | Single-arc refresh Path 20 s1.5 in 40 r12 tile (`HomePage.xaml:301`) | Half-RefreshCw again |
| Peripheral row icon | Path via `PageHelpers.Icon` 24 s1.5 in 40 r12 tile (`HomePage.xaml.cs:504-513`) | Mousepad category has **no icon**: switch falls through to Keyboard (`HomePage.xaml.cs:506-511`); Electron uses RectangleHorizontal |
| Apply colour icon | Palette Path 16 s2 (`HomePage.xaml.cs:593-595`) | Close |
| Settings peripheral row | Segoe glyph **E962** (mouse) / **E765** (keyboard) 28px, no tile (`W/Pages/SettingsPage.xaml.cs:555-562`) | **Glyph font, wrong size (28≠32), headphones/mousepad both get keyboard glyph** |
| Settings refresh | Segoe E72C 14 (`W/Pages/SettingsPage.xaml:274`) | Glyph/size gap as above |

### 1.4 Device Zones, Quick lighting, Studio, Colour engine

| Element | Electron | WinUI current | Gap |
|---|---|---|---|
| Zones header | `Layers` 20 primary (`E/components/nrgb/device-zones.tsx:21`) | Layers Path 20 s2 primary (`HomePage.xaml:384`) | Close |
| Zone row icon | Motherboard `Cpu`, header `Fan`, missing-ARGB `Cable`, detecting `Fan`; 20 s1.5 in 36×36 rounded-lg secondary tile, primary (`device-zones.tsx:36-38`; mapping `nrgb-data.ts:937,1155,1179,1194,1206`) | Cpu if label mentions motherboard/mainboard else Fan Path, 20 s1.5 in 36 r12 tile primary (`W/Pages/PageHelpers.cs:355-368`) | Cable/missing and detecting rows NOT FOUND in WinUI (detect-null = plain text, `PageHelpers.cs:325-329`); Fan geometry is a 4-blade swirl approximation (`PageHelpers.cs:68-72`) |
| Zone info (i) | `Info` 16 in 28×28 rounded-full button (`device-zones.tsx:118`) | Info Path 16 s2 in 28×28 r14 button (`PageHelpers.cs:474-482`) | Close; tooltip text hardcoded "Maximum 120 LEDs" vs Electron per-header `maxLeds` (`device-zones.tsx:110`) |
| Quick: Studio link | `Palette` 16 primary (`E/components/nrgb/quick-lighting.tsx:53`) | NOT FOUND (Home Quick lighting has no Studio link button; `HomePage.xaml:340-375`) | Missing element |
| Quick: Brightness label | `Sun` 18 primary (`quick-lighting.tsx:127`) | No icon, text only (`HomePage.xaml:355-364`) | Missing icon |
| Apply button (Quick + Studio) | `Check` 20 + label (`quick-lighting.tsx:154`, `E/components/nrgb/lighting-studio.tsx:343`) | Text only, no check (`HomePage.xaml:369`, `W/Pages/LightingStudioPage.xaml:278`) | Missing icon |
| Studio header | `WandSparkles` 20 primary (`lighting-studio.tsx:141`) | NOT FOUND (title text "Effects", `LightingStudioPage.xaml:52`) | Missing icon (page restructure, but icon absent) |
| Studio sliders | `Sun` 18 / `Gauge` 18 primary (`lighting-studio.tsx:321,329,54`) | No icons (`LightingStudioPage.xaml:143-166`) | Missing icons |
| Gradient stop remove | `X` 16 in 32×32 rounded-lg button (`lighting-studio.tsx:229`) | Segoe E711 11px (`LightingStudioPage.xaml:306`) and E711 in code (`LightingStudioPage.xaml.cs:1157-1159`) | Glyph, 11≠16 |
| Add stop / custom colour | `Plus` 16 primary / `Plus` 16 (`lighting-studio.tsx:241,299`) | Segoe E710 14 (`LightingStudioPage.xaml:131`) + E710 in code (`.xaml.cs:825-827`) | Glyph, 14≠16 |
| Effect select | `ChevronDown` 16 rotate-180 200ms; selected `Check` 16 primary; 20px conic disc for rainbow/cycle (`E/components/nrgb/effect-select.tsx:62,74-80,121`) | Native ComboBox (system chevron, no check mark); 20px Ellipse with **linear** rainbow gradient (`LightingStudioPage.xaml.cs:328-337,355-375`) | Chevron/check are OS glyphs; disc is linear not conic (§4) |
| Colour engine headers | `SlidersHorizontal` 20, `Palette` 16, `History` 16, `Heart` (favourite) (`E/components/nrgb/colour-engine-panel.tsx:239,332,429,362`) | NOT FOUND as icons (text headings only, e.g. `LightingStudioPage.xaml:489`) | Missing icons |
| LED preview header | `Activity` icon (`E/components/nrgb/led-preview.tsx:219`) | Activity Path 16 s2 primary in Studio (`LightingStudioPage.xaml:20-27`); Home preview uses an 8px pulsing dot instead (`HomePage.xaml:17`) | Studio close; Home differs |
| Status dots | 9px dot + soft-pulse ring scale 1→2.4 opacity .6→0, 2s ease-out infinite, active only (`E/components/nrgb/primitives.tsx:52-67`, `E/app/globals.css:76-85,103`) | Plain 9px Ellipse, no pulse ring on device/zone/sync dots (`HomePage.xaml:76,119,162,244`; `PageHelpers.cs:400-412`); Home preview dot pulses opacity 1→0.3, 900ms auto-reverse (`HomePage.xaml.cs:52-65`) | Pulse ring missing; preview pulse timing/shape differ from Electron soft-pulse |

**Summary of §1:** every Electron icon has a WinUI counterpart except
Sun/Gauge/WandSparkles/SlidersHorizontal/History/Heart/Check(Apply)/
Palette(Quick link)/RectangleHorizontal, which are absent. No WinUI
icon is the identical Lucide glyph (all Path approximations), and
9 places use Segoe glyphs instead (E72C ×4, E70D/E70E, E710 ×2,
E711 ×2, E962/E765 in Settings code).


---

## 2. Alignment / spacing

### 2.1 Device-card accent bar geometry (Home + Peripherals hub)

Electron: card `relative overflow-hidden rounded-xl border p-4 pl-5`,
accent `absolute inset-y-0 left-0 w-[3px]`, colour transition 300ms
(`E/components/nrgb/device-cards.tsx:44,50-56`;
`peripheral-hub.tsx:107,112-118`). The bar is a straight 3px strip
clipped by the card's 12px corner radius (`overflow-hidden`).

WinUI (`W/Pages/HomePage.xaml:49-55` Motherboard, :92 Argb, :135 Ram,
:183 Peripherals — identical pattern):

- Outer card: `GlowCardStyle` = BorderThickness 1, CornerRadius 12,
  Padding overridden to 0 (`W/Styles/Controls.xaml:311-317`).
- Inner `Grid` (no Clip anywhere — grep for `Clip` in Pages/MainWindow
  XAML: only the Composition sprite clip in `MainWindow.xaml.cs:152`).
- Accent: `Border Width="3" HorizontalAlignment="Left"
  CornerRadius="12,0,0,12"`, **no Height, no Margin, no
  VerticalAlignment** → default Stretch, so height = full inner Grid
  height = card height minus the 1px top/bottom border. Content
  StackPanel `Margin="20,16,16,16"` (Electron p-4 pl-5 = 16/20 ✓).

Why it can look out of bounds / out of line:

1. **Radius 12 on a 3px-wide element.** The requested top-left and
   bottom-left radii (12) are 4× the element width. WinUI must clamp
   or scale them; either way the painted left edge cannot match
   Electron's clipped straight strip: expect pill-like tapered ends
   (bar narrowing near top/bottom, leaving card-coloured notches at
   the corners) instead of the bar filling to the card's corner
   curve. Exact clamp behaviour NOT VERIFIED without a Windows build.
2. **No clip on the card.** Electron clips everything to the rounded
   rect. WinUI `Border` CornerRadius rounds its own background/border;
   child content is not reliably clipped to that radius (known WinUI
   behaviour, NOT VERIFIED here). The accent's top-left corner sits
   at (1,1) inside a corner curve of radius 12 — any unclamped
   square/arc paint there pokes outside the card outline.
3. **Hover lift + shadow.** On hover the whole card translates Y −4
   (300ms) and gets `ThemeShadow` + `Translation z=24` with receiver
   = the card grid (`W/Pages/HomePage.xaml.cs:73-95`). The accent
   moves with the card (correct), but the uncoloured ThemeShadow
   spreads beyond the card bounds into the 16px column gap and over
   neighbours — Electron's `shadow-glow` is violet and tighter
   (0 0 24px −4px). This is the most likely "extends out of bounds"
   visual.
4. **Peripherals hub accent height** stretches the full expanded
   height including the panel (`HomePage.xaml:183-188` inside the
   same Grid as header+panel) — matches Electron `inset-y-0`, ✓.
   But WinUI hub header padding is `20,16,16,16` on the header Grid
   and panel `20,16,16,16` (`HomePage.xaml:191,283`) vs Electron
   button `p-4 pl-5` and panel `px-4 py-4 pl-5`
   (`peripheral-hub.tsx:124,204`) ✓ equivalent.
5. Sync-row accent bars are a different invention: Width **4**,
   CornerRadius 2, Margin 0,2, full row height minus 4
   (`W/Pages/SyncCenterPage.xaml:47-49` etc.). Electron Sync has no
   accent bar at all (§1.2). If kept, 4px≠3px home bars = inconsistent
   accent language across pages.

Fix direction for Pass 3 (for the integrating worker, not done here):
make the accent a plain 3px rectangle (CornerRadius 0) and clip the
card content to a 12px rounded rect (Composition geometric clip or
`Border` + clip), or inset the bar (Margin 0,12,0,12, radius 1.5) if
clipping is unavailable — but that changes the Electron look; clipping
is the faithful option.

### 2.2 Other out-of-line risks

- **Negative margins**: power-dot glow ellipse Margin=-4
  (`MainWindow.xaml:239-241`), slider thumb halo ellipse 26×26
  Margin=-4 (`W/Styles/Controls.xaml:497`), logo slash Margin -8/-5/-10
  (`MainWindow.xaml:53,161`; `W/Pages/AboutPage.xaml:27`), splash
  Margin -16 (`W/Views/LoadingScreen.xaml:49`). All intentional, but
  the glow/halo discs have hard edges (no blur) and will read as rings
  outside their parent shapes.
- **Hover scale on swatches** 1.10 with centre transform
  (`W/Pages/PageHelpers.cs:233,254-270`; Studio `.xaml.cs:880-882,
  1030-1032,1125-1126`): scaled swatch overlaps neighbours — Electron
  does the same (`hover:scale-110`), ✓ faithful, but WinUI swatch
  spacing is 12 (`LightingStudioPage.xaml:105`) vs Electron gap
  (quick swatches `gap-2`? NOT VERIFIED — check before changing).
- **Card grid**: 3 equal columns, ColumnSpacing 16
  (`HomePage.xaml:38-44`) = Electron `grid-cols-3 gap-4` at xl
  (`device-cards.tsx:34`) ✓; but Electron collapses to 2/1 columns
  below xl/sm — WinUI grid is always 3 columns (narrow-window squeeze
  risk; top-nav collapse exists in shell, card grid does not adapt).
  NOT FOUND: any responsive column change for `DeviceCardsGrid`.
- **Page max width/padding**: WinUI StackPanel MaxWidth 1152,
  Padding 32,0,32,32, Spacing 24 (e.g. `HomePage.xaml:6-8`) vs
  Electron main `max-w-6xl gap-6 p-5 md:p-8` (`app-shell.tsx:1268`)
  = 1152/24/32 at md+ ✓. Title row is in the shell with
  Padding 32,32,32,24 (`MainWindow.xaml:214-215`) — total top offset
  differs from Electron (header is inside main flow), acceptable
  shell difference, noted.
- **Sidebar**: 220 wide ✓ (`MainWindow.xaml:36`; Electron `w-[220px]
  p-5 gap-8`, `sidebar.tsx:31`). WinUI nav Margin 20,14,20,8 +
  logo block Margin 20,20,20,6 vs Electron p-5 + logo px-2 pt-2 —
  logo/nav vertical rhythm differs by a few px. Sync card Padding 12
  r12 ✓ (`MainWindow.xaml:118-121`; Electron `rounded-xl p-3`,
  `sidebar.tsx:76`). Preview box Height 96 fixed
  (`MainWindow.xaml:104`) — Electron SidebarPreview height NOT
  VERIFIED here (led-preview.tsx not measured for this audit).
- **Focus ring inside vs outside**: Electron `ring-2` draws outside
  the element (box-shadow), WinUI FocusRing BorderThickness 2 is
  **inside** the button bounds (`W/Styles/Controls.xaml:82-84` etc.)
  → focus state shifts apparent border inward by 2px vs Electron.
  Electron also uses `ring-offset-2 ring-offset-card` on Apply/switch/
  swatches; WinUI has no offset anywhere (NOT FOUND).

### 2.3 Device Zones rows

Electron (`E/components/nrgb/device-zones.tsx`): card gap-4, title
22 bold + Layers 20 gap-3, description 13, list gap-1 (4); row
`h-16` (64) `px-3` (12) gap-4 (16) rounded-lg (=12), hover bg-accent
transition-colors 200, focus ring-2; tile 36 rounded-lg secondary,
icon 20 primary; name 16 medium truncate, detail 13 muted truncate;
status dot 9 + label 13 muted; LED input h-8 w-16 rounded-lg mono
14; info button 28 rounded-full. **No switch in the row** — the row
itself is the button.

WinUI (`W/Pages/PageHelpers.cs:306-540`, card `HomePage.xaml:377-401`):
row Height 64 ✓, CornerRadius 12 ✓, Padding 12,0 ✓, ColumnSpacing
16 ✓, tile 36 r12 ✓ icon 20 ✓, name 16 Medium ✓, detail 13 ✓,
dot 9 + label 13 ✓, LED input 64×32 r12 mono 14 ✓, info 28 r14 ✓,
ZonesPanel Spacing 4 ✓. Differences:

1. **Extra ToggleSwitch column** (`PageHelpers.cs:500-537`) squeezes
   the name/detail column and adds a control Electron does not have;
   with LED input + info + status + switch, narrow cards will
   truncate name/detail hard. TextTrimming CharacterEllipsis is set
   (✓) but no MaxLines — single-line assumed from NoWrap default.
2. **Detail text invented**: WinUI shows "Selected for apply" /
   "Not selected" / "Not verified — control not authorised"
   (`PageHelpers.cs:385-388`); Electron detail is the board model or
   "N LEDs configured" / "LED count not configured"
   (`nrgb-data.ts:1157,1175-1177`). WinUI detail duplicates the status
   label and loses the LED-count information.
3. **Hover is instant**: `row.Background = AccentBrush` on
   PointerEntered, transparent on exit, no 200ms fade
   (`PageHelpers.cs:522-525`). Electron transitions 200ms ease-out.
4. **No keyboard focus**: row is a Border, not focusable; Electron row
   is a `<button>` with focus-visible ring-2. Accessibility gap.
5. Card padding 20 (GlowCardStyle) vs Electron Card p-5 md:p-6
   (20/24) (`E/components/nrgb/primitives.tsx:9`); title icon gap
   Spacing 12 ✓ (gap-3); description text identical ✓.
6. Status label logic: WinUI authorised+applied=Synced, else
   Off/Selected/Not selected; unauthorised = header.Status or
   "Not verified" (`PageHelpers.cs:335-342`) — broadly Electron's
   channelGroupState, but Electron also has "Partially synced /
   Partially selected" for the motherboard group row (NOT FOUND in
   WinUI zones).

### 2.4 Peripherals tile layout

Electron hub header: trio cluster gap-2 (8), tiles 44 rounded-xl,
found = border-primary/60 bg-primary/10 text-primary, missing =
border-border bg-secondary text-muted opacity-60, transition-colors
300 (`peripheral-hub.tsx:129-146`); title 17 bold leading-tight,
status line 13 gap-2, sync chip hidden below sm, chevron 36 circle.
Expanded: sync panel rounded-lg border bg-secondary/40 px-4 py-3
gap-4, tile 40 rounded-xl; rows py-3.5 (14) gap-x-4, tile 40
rounded-xl icon 24, name medium leading-tight, note 13
leading-relaxed, badge rounded-full px-3 py-1 text-xs, Apply h-10
rounded-lg px-4 text-sm medium.

WinUI (`HomePage.xaml:190-330`, rows `HomePage.xaml.cs:460-640`):
trio Spacing 8 ✓ tiles 44 r12 ✓ opacity 0.6 missing ✓ (found-state
brushes set in code, `HomePage.xaml.cs:395` area); title 17 Bold ✓
(no leading-tight equivalent — TextBlock default line height);
header ColumnSpacing 16 ✓; chevron 36 r18 ✓; sync panel r12
Padding 16,12 ✓ tile 40 r12 ✓; rows Padding 0,14/0,14 with divider
border ✓ (≈py-3.5 + divide-y), tile 40 r12 icon 24 ✓, name **14**
Medium (Electron 16) (`HomePage.xaml.cs:529`), note 13 ✓; chips
CornerRadius **12** Padding 12,4 (`HomePage.xaml.cs:556-585`) vs
Electron badge rounded-full — chip ends are less round than Electron;
Apply Height 40 r12 Padding 16,0 ✓ icon Palette 16 ✓. Expand/collapse
is Visibility toggle (instant) vs Electron grid-rows 0fr→1fr 300ms
ease-out animation (`peripheral-hub.tsx:196-201`) — **no height
animation in WinUI** (NOT FOUND). Hub card hover: Electron
hover:border-primary/60, open = border-primary/60 + shadow-glow,
300ms; WinUI hub gets the generic card hover lift −4 + ThemeShadow
(`HomePage.xaml.cs:70-108` AttachCard) — lift is **not** in Electron
for the hub (only device cards lift).


---

## 3. Button / animation values

Tailwind `ease-out` = `cubic-bezier(0,0,0.2,1)`; WinUI equivalent used
throughout is `KeySpline="0,0,0.2,1"`. That mapping is exact.

### 3.1 Exact-value table

| Behaviour | Electron (exact) | WinUI (exact) | Verdict |
|---|---|---|---|
| Secondary button | h-10 (40), rounded-lg, px-4, text-sm, transition-colors 200 ease-out, hover border-primary/60 + bg-accent, disabled opacity-50 + hover reset, focus ring-2 (`E/components/nrgb/secondary-pages.tsx:35`) | Height 40, CornerRadius **8**, Padding 16,0, FontSize 14, hover overlay AccentBrush + border Primary60Brush fade 200 spline, disabled opacity 0.5 instant, focus ring 2 inside (`W/Styles/Controls.xaml:21-93,368-381`) | Match except radius 8≠12 (§3.3) and focus ring inside/no offset |
| Apply button | h-12 (48), rounded-lg, gradient primary→primary-strong, font-medium, transition-all 200 ease-out, hover shadow-glow + brightness-110, active scale-[0.98], disabled opacity-50, hover glow/brightness reset when disabled, ring-2 + ring-offset-2 (`quick-lighting.tsx:152`, `lighting-studio.tsx:341`) | Height 48, CornerRadius 12 ✓, VioletGradient, SemiBold, hover overlay #1FFFFFFF (white 12%) fade 200, press scale 0.98 200 spline, disabled 0.5 (`Controls.xaml:236-310,395-412`) | Scale/height/radius match; **no hover glow** (HoverBorder exists in template but PointerOver never animates it — dead element, `Controls.xaml:294-297`); brightness-110 approximated by white overlay; no ring offset; Check icon missing (§1.4) |
| Nav button | h-11 (44), rounded-lg, px-3, text-[15px], gap-3, transition-all 200, active gradient + shadow-glow + font-medium, inactive muted hover bg-accent + text-foreground, ring-2 (`sidebar.tsx:48-56`) | Height 44, CornerRadius **8**, Padding 12,0, FontSize 15, Spacing 12, hover overlay 200 (`Controls.xaml:94-161,337-354`) | Radius 8≠12; active glow = ThemeShadow in code (`MainWindow.xaml.cs:107-123`), uncoloured |
| Mobile pill nav | h-9 (36), rounded-lg, px-3, text-sm, gap-2, active gradient (no glow), inactive bg-card (`sidebar.tsx:98-105`) | Height 36, CornerRadius 12 ✓, Padding 12,0, FontSize 14 (`Controls.xaml:355-367`) | Match |
| Power pill | h-11 (44), rounded-full, pl-4 pr-2, gap-3, text-sm, transition-all 200, hover border-primary/60 only, disabled opacity-50, dot 8 + glow, icon circle 32 primary/20 (`page-header.tsx:36-62`) | Height 44, CornerRadius 22, Padding 16,0,8,0, Spacing 12, hover border Primary60 200, press overlay 0.08 (Electron: no press effect), disabled 0.5 (`Controls.xaml:163-235,382-394`) | Close; press overlay is WinUI-only; dot glow is hard disc (§2.2) |
| Switch | 44×24 rounded-full border, knob 16 (size-4) shadow-md, translate-x-1→translate-x-6 (4→24), transition-colors/transform 200 ease-out, disabled opacity-**40**, ring-2 + offset-2 (`primitives.tsx:28-46`) | 44×24 r12, knob 16 white Margin 4 + translate 0→20 (knob x 4→24 ✓), colour+knob 200 spline, disabled opacity **0.5**, no knob shadow, no ring offset (`Controls.xaml:524-640`) | Geometry exact; disabled opacity and knob shadow differ |
| Slider | track h-6 rounded-full gradient primary-strong→primary→border at --val, thumb 18 foreground, shadow 0 2px 8px black/45 + ring 4px violet/25, hover/active scale 1.12 + ring 6px violet/30, transition transform+shadow 200 ease-out, focus outline 2 offset 4 (`E/app/globals.css:386-461`) | track Height 6 Radius 3, thumb 18 white + 26 halo ellipse Margin=-4, hover/pressed scale 1.12 200 spline, disabled 0.5 (`Controls.xaml:414-515`) | Scale/track match; halo hard-edged, no thumb drop shadow, focus outline NOT FOUND in template |
| Device card hover | transition-all **300** ease-out, hover −translate-y-1 (−4) + border-primary/60 + shadow-glow, supported only; unsupported opacity-70; accent colour 300 (`device-cards.tsx:44-56`) | Lift −4 300 spline, border Primary60 instant swap, ThemeShadow z24, unsupported opacity 0.7, accent ColorAnimation 300 (no easing specified = default) (`HomePage.xaml.cs:70-108,164-185`) | Lift/opacity match; border swap not transitioned; glow uncoloured/wider |
| Card entrance | animate-fade-up 0.45s cubic-bezier(0.2,0.7,0.2,1) both, translateY 10→0, stagger index×80ms, hub after cards (`globals.css:87-100`, `device-cards.tsx:41,106`) | Fade+rise 10→0, 450ms KeySpline(0.2,0.7,0.2,1), delay i×80ms, 4 cards (`HomePage.xaml.cs:110-162`) | Exact |
| Page change | animate-fade-up 0.45s same spline, translateY 10 (`app-shell.tsx:1311`) | Frame fade+rise 10, 450ms same spline (`MainWindow.xaml.cs:335-365`) | Exact |
| Banner entrance | animate-fade-up 0.45s (`app-shell.tsx:1277`) | Global banner fade+rise in shell code (`MainWindow.xaml.cs:233-265`) | Match (verify delay none) |
| Hub expand | grid-rows 0fr→1fr transition-all 300 ease-out, motion-reduce off (`peripheral-hub.tsx:196-201`) | Visibility Collapsed/Visible, instant (`HomePage.xaml:282`) | **Missing animation** |
| Chevron rotate | transition-all 300 ease-out rotate-180 (`peripheral-hub.tsx:182-185`); effect-select chevron 200 (`effect-select.tsx:74-80`) | RotateTransform animated in code (hub); ComboBox chevron is system | Hub match in spirit; verify duration in code before Pass 3 sign-off |
| Effect dropdown | list: transition-all 200 ease-out, translate-y −4→0, opacity 0→1, rounded-lg, shadow-2xl, p-1, item h-10 rounded-md px-3 text-sm transition-colors **150**, disabled opacity-40 (`effect-select.tsx:85-121`) | Native ComboBox popup, item MinHeight 36 Padding 12,6 (`Controls.xaml:656-664`) | Popup animation/shadow/item height are OS defaults, not Electron values |
| Swatch hover | scale-110 transition-transform 200 ease-out (quick 36px, studio 32px, colour 24px) (`quick-lighting.tsx:88`, `lighting-studio.tsx:207,283,290`, `colour-engine-panel.tsx:223`); gradient preset pill hover scale-**105** (`colour-engine-panel.tsx:418`) | Scale 1.1 200 spline (PageHelpers/Studio code, §2.2) | 1.10 match; 1.05 preset-pill variant NOT FOUND in WinUI |
| Zone row hover | transition-colors 200 ease-out bg-accent (`device-zones.tsx:53-58`) | Instant background swap (`PageHelpers.cs:522-525`) | **Missing transition** |
| Status dot pulse | soft-pulse 2s ease-out infinite, scale 1→2.4, opacity .6→0 (`globals.css:76-85`) | NOT FOUND on status dots; preview dot opacity 1→.3 900ms auto-reverse (`HomePage.xaml.cs:52-65`) | **Missing/different** |
| LED colour transition | filter/box-shadow 0.25s ease-out; cycle/rainbow no transition (`globals.css:109,152-165`) | Native repaint (Pass 2 doc); exact per-frame behaviour NOT re-verified in this audit | Claimed match, unverified |
| Splash | rise 1.6s cubic-bezier(0.2,0.7,0.2,1) translateY 14, delays 0/0.35/0.7; status 0.8s translateY 6; leave opacity 500 ease-out; min visible 3500ms (`E/components/nrgb/splash-screen.tsx:223,274,298` + Pass 2 doc) | Same numbers in `W/Views/LoadingScreen.xaml.cs:193-310` (800/500/1600, spline 0.2,0.7,0.2,1 and 0,0,0.2,1) | Exact per code |
| Reduced motion | `prefers-reduced-motion` kills animations (`globals.css:481,535`); motion-reduce:transition-none on hub | `UISettings.AnimationsEnabled` checks before card stagger/hover/preview (`HomePage.xaml.cs:113-119` etc.) | Equivalent intent; button-template storyboards do **not** check it (200ms fades always run) |
| Disabled opacity (general) | 50 buttons/power/select-all, 40 switch + gradient-stop-remove + dropdown item | 0.5 everywhere in templates | Switch/remove/item should be 0.4 |

No `scale-95` anywhere in Electron (grep: 0) — press scale is only
Apply 0.98. Pass 2 doc's "press scale-95/0.98" is inaccurate for the
current Electron code.

### 3.2 Shadows / glow

Electron tokens (`E/tailwind.config.ts:69-72`): `shadow-card` =
`0 10px 30px -12px rgb(0 0 0/0.6), 0 0 0 1px rgb(139 92 246/0.04)`;
`shadow-glow` = `0 0 24px -4px rgb(139 92 246/0.65)`. Card = rounded-xl
border bg-card p-5 md:p-6 shadow-card (`primitives.tsx:9`).

WinUI: `GlowCardStyle` has **no shadow at all** — background + 1px
border + r12 + padding 20 (`Controls.xaml:311-317`). ThemeShadow
(uncoloured, receiver-dependent) is added only on hover/active-nav/
studio-tab in code (`HomePage.xaml.cs:80-84`,
`MainWindow.xaml.cs:117-120`, `LightingStudioPage.xaml.cs:244-247`).
Real coloured Composition drop shadows exist only on the title accent
bar (blur 20, opacity .65, violet — `MainWindow.xaml.cs:139-153`),
splash logo (opacity .45 — `LoadingScreen.xaml.cs:319-324`) and LED
cells (opacity .70 — `Controls/LedStripControl.xaml.cs:115-125`).
So at rest, every WinUI card is flat where Electron has a soft drop
shadow + violet ring; on hover the shadow is grey/black, not violet.
Still an approximation (§4).

### 3.3 Radii — the systematic gap

Electron radius token `--radius: 1rem` (16px, `globals.css:27`);
Tailwind config overrides lg = 16−4 = **12**, md = 16−8 = **8**,
sm = 16−12 = **4** (`tailwind.config.ts:73-77`); xl keeps the Tailwind
default 12. Usage counts in Electron components: rounded-full ×29,
**rounded-lg ×34 (=12)**, rounded-xl ×10 (=12), rounded-md ×2 (=8),
rounded-sm ×1 (=4).

WinUI CornerRadius counts (Pages+MainWindow+Styles): **8 ×35**,
12 ×15, 999 ×8, 2 ×5, 12,0,0,12 ×4 (accent bars), 18/16/6/3 ×1 each.

So WinUI's dominant radius (8) is Electron's rare md value, and
Electron's dominant radius (12, lg+xl = 44 uses) is WinUI's minority.
Concrete wrong-8s: SecondaryButtonStyle (`Controls.xaml:376`),
NavButtonStyle (:348), default Button (:334), InnerPanelStyle (:322),
TextBox/NumberBox (:681,696), Sync icon tiles
(`SyncCenterPage.xaml:54` etc.), banner dismiss
(`MainWindow.xaml:292-296`), Studio tab buttons + Add stop
(`LightingStudioPage.xaml:68,75,127`). Correct-12s already: cards,
Apply, ComboBox, pill nav, trio/row tiles, zone rows, gradient input.
Pass 2's radius table ("secondary/input/inner = 8") contradicts the
Electron token math and the WinUI code comment at
`Controls.xaml:11-13`, which itself says rounded-lg = 12. **This is
the single largest systematic visual difference.**


---

## 4. Pass 2 known differences — still present?

Source list: `W/docs/REPLICA-PASS2-2026-12-15.md` "Remaining
differences" + spec-vs-code resolutions, checked against current code.

| # | Pass 2 item | Still present? | Evidence |
|---|---|---|---|
| 1 | Nav/device icons are approximations, not identical glyphs | **YES** | All Path geometry hand-drawn (`PageHelpers.cs:55-99`, `MainWindow.xaml:65-95`); Settings cog is spokes, ARGB is a plug, 9 Segoe glyphs remain (§1) |
| 2 | Card hover-lift/glow only on interactive cards/buttons; shadow approximation | **YES** | GlowCardStyle has no shadow (`Controls.xaml:311-317`); ThemeShadow only on hover/active (`HomePage.xaml.cs:80-84`); Apply hover glow missing entirely (§3.1); hub lift added where Electron has none (§2.4) |
| 3 | Conic disc (rainbow-ring) | **YES — still linear** | Electron `.rainbow-ring` conic-gradient 8 stops (`globals.css:199-200`), used 20px in effect select (`effect-select.tsx:62`). WinUI effect dot = Ellipse + LinearGradientBrush left→right, same 8 stops (`LightingStudioPage.xaml.cs:328-375`). No ArcSegment/conic anywhere in WinUI (grep: 0). Sidebar preview correctly has no ring (Spectrum = full-fill hue, `Controls/SidebarPreviewControl.cs:14-22`) — that part matches current Electron |
| 4 | Profile gradient stops restored from local look mirror, not engine payload | **YES, and asymmetric** | Sync save writes mirror incl. Stops (`SyncCenterPage.xaml.cs:536,671-692`), Sync apply restores stops from mirror (:570,721), missing mirror = banner "look not restored" (:574-585). **Settings profile save/apply has no mirror at all** (`SettingsPage.xaml.cs:362-433` — no SaveMirror/LoadMirror, no GradientStops), so a profile saved/applied in Settings never restores stops on screen. Electron profile payload behaviour NOT re-verified here |
| 5 | Settings peripheral category read from device name | **YES** | `SettingsPage.xaml.cs:481-495` name matching (MS68/Model O/headset/mousepad, else "Peripheral"); icon also name-derived and wrong for headset/mousepad (§1.3). Home category similarly name-derived (`PageHelpers.cs:199-208`, default keyboard) |
| 6 | About firmware string absent (Detected/Not detected only) | **YES** | No firmware field in WinUI detect model (grep firmware: only comments, `AboutPage.xaml.cs:14`); Controller row = Detected/Not detected (`AboutPage.xaml:80-90` area). Electron shows `firmware ?? 'Detected'` (`secondary-pages.tsx:1127`). Honest, but still a difference. **Note §6: the Version row itself must now be removed under the ZERO rule, which also removes this row's neighbour** |
| 7 | Mocks are 1.5× PIL renders, not pixel-identical | **YES** (by design) | `docs/mocks/*.png` labelled MOCK; generator `tools/make_mocks.py` (not edited here). Mocks still draw version text (§6) |
| 8 | Spec-vs-code: Sync Profiles+Master, Settings 5 cards, Preferences 6 rows, About 5 rows, help 6 items, 4 gradient presets, PENDING CAPTURE badge, power pill in title row, global banner | **All still as Pass 2 resolved them** (spot-checked: global banner `MainWindow.xaml:266-330`; power pill title row :232-262; Sync accent/tile/badge rows §1.2) | These are deliberate merges, not regressions. New conflict found by this audit: **Sync row accent bar + icon tile + badge have no Electron-code basis** (Electron row = bare 32 icon, `secondary-pages.tsx:76-99`) — if Pass 3 follows code over screenshot, remove them; if screenshot wins, keep and document. Parent decision needed |
| 9 | Radius table in Pass 2 doc (secondary/input = 8) | **Doc wrong vs Electron tokens** | §3.3: rounded-lg = 12. Code comment `Controls.xaml:11-13` agrees with tokens, styles disagree with both |
| 10 | Animation table in Pass 2 doc | Mostly exact; two inaccuracies | "press scale-95/0.98" — no scale-95 in Electron; "disabled opacity 0.45–0.5" — templates are uniformly 0.5, Electron switch/item are 0.4 (§3.1) |
| 11 | NOT VERIFIED: Windows compile, clean install, real-light apply, pixel match, smoothness | **Still NOT VERIFIED** | No build was run for this audit (Linux, read-only). Nothing in the tree proves otherwise |

---

## 5. Prioritized fix checklist for Pass 3 integration

P0 = visible on every page / owner will spot first. P1 = page-level.
P2 = polish. Owners are the other workers (XAML/C#/mocks) — this audit
edits none of them.

### P0
- [ ] **Version ZERO removal** — every item in §6 (sidebar, About,
      tray, docs, mocks, metadata, tests/validate, zip name
      `NRGB-WinUI-Native-Stage3.zip`).
- [ ] **Radius sweep 8→12** for secondary/nav/default buttons, inner
      panels, text/number inputs, Sync tiles, banner dismiss, Studio
      tabs/Add-stop (§3.3). Keep md=8 only where Electron says
      rounded-md (dropdown items) and sm=4 where rounded-sm.
- [ ] **Accent bar clip**: plain 3px bar + rounded-rect clip on device
      cards and hub; remove CornerRadius 12,0,0,12 (§2.1). Decide
      Sync accent/tile/badge keep-or-remove (§4 #8) before touching.
- [ ] **Settings nav icon**: redraw as a cog; **ARGB icon**: redraw as
      cable, not plug (§1.1-1.2). Unify Home vs Sync RAM/Peripherals
      geometry.
- [ ] **Replace Segoe glyphs with Path icons** at Electron sizes:
      E72C refresh 14→16 (×4), E710 plus 14→16, E711 X 11→16,
      E962/E765 Settings rows 28→32 bare, E70D/E70E chevron (§1).

### P1
- [ ] Missing icons: Check 20 on Apply (Home+Studio), Sun 18
      (Quick+Studio brightness), Gauge 18 (speed), Palette 16 Quick
      Studio-link, WandSparkles 20 Studio header,
      SlidersHorizontal/Palette/History/Heart colour-engine headers,
      RectangleHorizontal mousepad (§1.3-1.4).
- [ ] Hub expand/collapse height animation 300ms ease-out +
      reduced-motion off; remove hub hover lift, add open-state
      border/glow (§2.4).
- [ ] Zone row: 200ms hover fade, keyboard focus + ring, detail text
      = model / LED count (needs detect data — if unavailable, say so
      in UI honestly rather than duplicating status), decide on the
      extra switch column (§2.3).
- [ ] Apply hover glow (violet Composition shadow or border+overlay
      that actually animates — remove dead HoverBorder), focus ring
      offset, switch/item disabled opacity 0.4, knob shadow (§3.1).
- [ ] Status-dot soft-pulse ring 2s (scale 2.4, opacity .6→0);
      fix Home preview pulse to match or use Activity icon (§1.4).
- [ ] Conic disc for effect-select rainbow/cycle dot (arc segments
      or Composition conic equivalent) (§4 #3).
- [ ] Settings profile mirror parity with Sync (stops restore), or
      document why not (§4 #4).
- [ ] Card resting shadow: coloured Composition shadow approximating
      shadow-card, or explicitly accept flat + document (§3.2).

### P2
- [ ] Chip/badge radius 12→999 (peripheral rows), power-dot/slider
      halo blur instead of hard discs, nav logo rhythm px, sidebar
      preview height vs Electron, responsive device-card columns,
      dropdown popup values, 1.05 preset-pill hover, reduced-motion
      check in button templates (§2-3).
- [ ] Update Pass 2 doc inaccuracies (radius table, scale-95) in the
      Pass 3 doc; regenerate mocks after version removal; re-run
      tests/validate with ZERO-rule checks (§6).

---

## 6. Version-display inventory (ZERO rule)

Rule (Dawood, 2026-12-15): Native stays at ZERO — **no version display
in Native UI/docs/mocks**; zip renamed `NRGB-WinUI-Native-Stage3.zip`.
Electron V1.1 is separate. Everything below currently displays/brands
a Native version and must be removed/renamed by the owning workers.
(Font licence "Version 1.1" texts and Windows registry
`CurrentVersion` paths are not Native branding — excluded. Engine
version reported by the backend, `SettingsPage.xaml.cs:203`, is
hardware data, not Native version — parent to confirm it may stay.)

### 6.1 UI (visible in the app)
- Sidebar sync card: `v1.00 · ASUS only` — `W/MainWindow.xaml:126`
  (Electron sidebar shows `v{version} · ASUS only`,
  `E/components/nrgb/sidebar.tsx:79` — Native must drop the version
  part, e.g. "ASUS only" or nothing; parent decision).
- About heading `N/RGB 1.00` — `W/Pages/AboutPage.xaml:35`.
- About Version row label+value `Version` / `1.00` —
  `W/Pages/AboutPage.xaml:48-52` (whole row to remove; Support/
  Controller/Publisher/Licence rows stay).
- About update-check strings: User-Agent `N-RGB/1.00`
  (`W/Pages/AboutPage.xaml.cs:45`), "You are on version 1.00." (:66),
  "You are on version 1.00" / "latest version (1.00)" (:92-94),
  comparison `new Version(1,0,0)` (:90) and tag parsing (:108-113) —
  update check itself needs a parent decision under ZERO (compare
  against what?).
- Tray tooltip `N/RGB 1.00` — `W/Services/TrayService.cs:204`.
- Code constants feeding UI: `AppState.Version = "1.00"`
  (`W/Models/AppState.cs:173`), detect fallback `Version = "1.00"`
  (:101, used `W/Services/NeuroEngineService.cs:85`).
- Comments branding version (not visible, still clean): 
  `W/Pages/CompatibilityPage.xaml:1`, `W/Pages/LightingStudioPage.xaml:1`,
  `W/Pages/LightingStudioPage.xaml.cs:27`, `W/Pages/AboutPage.xaml:6,15`,
  `W/Pages/AboutPage.xaml.cs:12`, `W/Styles/Typography.xaml:5`
  ("numbers/version").

### 6.2 Metadata / package
- `W/NRGB.WinUI.csproj:3` comment "Version 1.00", `:23`
  `<Version>1.0.0</Version>`, `:24` `<FileVersion>1.0.0.0</FileVersion>`,
  `:25` `<AssemblyVersion>1.0.0.0</AssemblyVersion>` → ZERO means
  0.0.0 / 0.0.0.0 or removal; parent to confirm which (assembly
  version 0.0.0.0 is legal). Product/Company/Copyright (:26-28) stay.
- Package name `NRGB-WinUI-V1.1-Stage2.zip` →
  `NRGB-WinUI-Native-Stage3.zip` in: `W/README.md:158`,
  `W/RELEASE-MANIFEST.txt:1,4` (also "N/RGB WinUI 1.00" :1),
  `W/docs/REPLICA-PASS2-2026-12-15.md:15`, `W/tools/validate.py:87-88`,
  `W/tests/run_tests.py:574-575`.

### 6.3 Docs
- `W/README.md:3` "Version **1.00**", :11 "Version is **1.00**
  everywhere", :79 `v1.00 · ASUS only`, :148 "About Version 1.00".
- `W/docs/HARDWARE-MATRIX.md:3`, `W/docs/DEPENDENCY-LICENSE-AUDIT.md:3`
  (+ User-Agent mention :48), `W/docs/TEST-REPORT-2026-12-14.md:3,10,23`,
  `W/docs/REPLICA-EFFECTS-2026-12-15.md:3`,
  `W/docs/REPLICA-PASS2-2026-12-15.md:3,52,150-152,204` — all
  "Version 1.00" headers/rows.
- `W/tests/README.md:3,21`; `W/tests/windows-clean-install-check.ps1:1`
  "N/RGB WinUI 1.00".
- This audit file itself mentions versions only as inventory/rule —
  no Native version branding.

### 6.4 Mocks
- `W/tools/make_mocks.py:366` sidebar `v1.00 · ASUS only`, :800
  `N/RGB 1.00`, :808 `("Version", "1.00")` row, :793/:10 comments.
- Rendered PNGs containing the above: `W/docs/mocks/winui-home.png`,
  `winui-about.png`, `winui-lighting-studio.png`,
  `winui-sync-center.png`, `winui-compatibility.png`,
  `winui-splash.png` (binary grep hits; regenerate after generator
  fix — settings mock had no hit).

### 6.5 Tests / validate (currently assert the version exists)
- `W/tools/validate.py:4` "version 1.00 only", :35-36 checks
  "no wrong version 1.2.0" / "version 1.00 present", :87-88 Stage2
  zip name.
- `W/tests/run_tests.py:64` assembly version check, :177-178
  "version 1.00, never 1.2.0", :199 About expects "N/RGB 1.00",
  :261 expects `v1.00 · ASUS only`, :509-512 About version row check,
  :574-575 Stage2 zip name.
- These must flip to asserting **absence** of Native version display
  (and the Stage3 zip name), otherwise removal will fail the suite.

### 6.6 Not Native version (leave alone)
- Electron V1.1 / Electron sidebar+About version (separate track).
- Font licences (SIL OFL Version 1.1), package versions in csproj
  (:31-32), TargetPlatformMinVersion (:7), device-database
  schemaVersion, registry `CurrentVersion\Run` paths.

---

## 7. Method / limits

Read-only grep + file reads of both trees; no build, no rendering, no
hardware. Icon-shape judgements are from Path geometry vs Lucide
component names, not pixel comparison. WinUI clipping/shadow behaviour
and all pixel-match claims remain NOT VERIFIED until Dawood's PC
build/screenshots. Other workers may have changed files after the
snapshot time above — re-grep before integrating.
