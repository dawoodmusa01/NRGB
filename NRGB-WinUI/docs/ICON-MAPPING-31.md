# N/RGB Native 0.1 — 31-Icon System Mapping (slice D, 2026-12-15)

Dawood master directive 2026-12-15 17:44 PKT. All 31 lucide-react
0.446.0 identities from the Electron extraction are accounted for:
22 were already in Native, 9 are added by this slice as resources
only. Total base resources in `Styles/Icons.xaml` = **48** = 31 canonical
+ `IconSync` (RefreshCw nav alias, same geometry as `IconRefresh`)
+ 16 Native-only icons (plus 20 duotone accent geometries = 68 XAML keys total). Every resource
has an exactly mirrored string constant in `Pages/PageHelpers.cs`.

**Source (every row):** clean-room geometry drawn for N/RGB in the
Lucide visual language — a verified equivalent, **never claimed as
original Lucide SVG path data** (the extraction contained no SVG
geometry). Lucide is ISC-licensed; this geometry is N/RGB code,
GPL-3.0, Copyright Dawood Musa. No bitmaps, emoji, icon fonts,
runtime URLs, or second (filled) family.

## System

- 24x24 grid, optical centring (bbox centre (12,12) unless the
  glyph's own optics say otherwise — shields (12,12.15)), stroke
  only, `Fill=Transparent`, round caps/joins at every usage.
- Canvas rule: fixed 24x24 `Canvas` inside the `Viewbox` before
  scaling, in XAML and in `PageHelpers.Icon()`. A bare Path scales
  to its geometry bounds and renders oversize/heavy.
- Dots are 0.1-unit round-cap segments: dot diameter = stroke, so
  Dot/GripVertical/MoreHorizontal (and shield/info/palette dots)
  are stroked at **2 only**; 1.5 would shrink them.
- Selected/active = colour + gradient/primary-10 background
  (Electron), never a filled variant. Disabled = muted stroke at
  reduced opacity, never a different glyph.

### Size / stroke table (system)

| Context | Size | Stroke |
|---|---|---|
| Sidebar nav | 20 | 2 |
| Compact / pill nav | 16 | 2 |
| Header | 18-20 | 2 |
| Power | 20-22 | 2 |
| Primary action | 18 (Apply check 20) | 2 |
| Secondary action | 16 | 2 |
| Device tile | 24 | 1.5 |
| Large device card | 32-40 | 1.5 |
| Zone tile | 20 | 1.5 |
| Status | 14-16 | 2 |
| Tooltip | 14 | 2 |
| Dropdown | 14 | 2 |
| Dialog close | 18 | 2 |
| Empty state | 32-40 | 1.5 |

Effective stroke = strokeWidth x size/24, exactly like the
Electron SVG. `PageHelpers.Icon()` defaults 2 up to 20px / 1.5
above; zone tiles pass 1.5 explicitly (slice D).

## Semantics (binding on every placement)

- **Check** green only for genuine, engine-confirmed success.
  Current uses are white (Apply) and primary (selected effect) —
  selection is not success and is never green.
- **ShieldCheck** verified/healthy/success/protected only;
  **ShieldAlert** warning/conflict/blocked only. One shared outer
  shield, inner mark centred, never a cross, never swapped.
- **RefreshCw** rotates only during an actual refresh/diagnostics
  run (Compatibility diagnostics spin, reduced-motion aware).
  Known deviation outside this slice's files: Settings/Sync
  hover rotates the icon 180 degrees — flagged for the parent,
  not claimed compliant.
- **Fan** marks a fan/header zone row; it never implies fan-speed
  control (none exists in 0.1).
- **Gauge** labels the speed control; it shows no measurement
  and implies no telemetry.
- **GripVertical** only on a genuinely draggable row.
  **MoreHorizontal** only where a real overflow menu exists.
  **Search** only with a real search field. None of the three
  exists in 0.1, so all three stay unplaced.
- **X** red only for destructive actions; dismiss/remove uses
  muted/text. Current X uses are muted/text — compliant.
- **Power** arc/stem centred on x=12; state is carried by the
  label + dot + circle colour together, never the glyph alone.
- **Circle/Dot** never the sole status carrier: a text label
  always sits beside a status dot.
- **Activity** = preview/diagnostics label only, never hardware
  telemetry. **Cpu/Cable/MemoryStick/Keyboard** = detected
  device category; detection is never presented as control
  (RAM stays detected-only, switch disabled).
- **Chevrons** point in the direction of travel/expansion;
  collapse is ChevronDown rotated 180, so ChevronUp/Left are
  not needed for that and stay unplaced.

## The 31

A11y for every row: the glyph is decorative; the parent control
carries `AutomationProperties.Name` and/or a visible text label
(nav, power pill, banner dismiss/retry verified in XAML). No
icon-only control without a name. Test for every row: parsed
XAML-vs-mirror coordinate comparison (zero drift), grid-bounds
and arc-radius check, PIL contact sheet read back at
14/16/20/24/40px; Windows rendering NOT VERIFIED.

| # | Identity | Resource / mirror | Source / Electron mapping | Size/stroke (actual) | Colour / container | Placement | Behaviour |
|---|---|---|---|---|---|---|---|
| 1 | Activity | IconActivity / ActivityIcon | CR equiv.; Electron LED-preview | 16/2 | Primary, bare in header row | Home preview header, Studio preview header | Dims with preview state; no telemetry claim |
| 2 | ArrowLeft | IconArrowLeft / ArrowLeftIcon | CR equiv.; Electron unused components/ui only | — (system: secondary 16/2) | — | **UNUSED** — no back navigation exists; no placement invented | Place only on a real back action |
| 3 | ArrowRight | IconArrowRight / ArrowRightIcon | CR equiv.; Electron unused components/ui only | — (16/2) | — | **UNUSED** | Place only on a real forward action |
| 4 | Cable | IconCable / CableIcon | CR equiv.; Electron ARGB headers | 40/1.5 Home, 32/1.5 Sync | Muted→Primary when supported, device card | Home + Sync ARGB card | Connector housings + cable, never mains prongs |
| 5 | Check | IconCheck / CheckIcon | CR equiv.; Electron apply/select | 20/2 Apply, 16/2 selected | White on Apply gradient; Primary on selected effect row | Home + Studio Apply, Studio effect list | Green only on genuine confirmed success (no current green use) |
| 6 | ChevronDown | IconChevronDown / ChevronDownIcon | CR equiv.; Electron expand/dropdown | 16/2, 20/2 catalogue | Muted/Primary, bare | Home peripherals, Studio effect dropdown, Compatibility catalogue | Rotates 180 when open (150ms, reduced-motion aware) |
| 7 | ChevronLeft | IconChevronLeft / ChevronLeftIcon | CR equiv.; Electron unused components/ui only | — (16/2) | — | **UNUSED** (mirror of ChevronRight) | Only for real leftward travel/collapse |
| 8 | ChevronRight | IconChevronRight / ChevronRightIcon | CR equiv.; Electron zones row | — (16/2) | — | **UNUSED in Native** (resource existed; zone rows have no chevron) — documented, not placed | Only where a row truly navigates/expands right |
| 9 | ChevronUp | IconChevronUp / ChevronUpIcon | CR equiv.; Electron unused components/ui only | — (16/2) | — | **UNUSED** (collapse = ChevronDown rotated) | Only if rotation is not used |
| 10 | Circle | IconCircle / CircleIcon | CR equiv.; Electron unused components/ui only | — (status 14-16/2) | — | **UNUSED** (status dots are Ellipses + text) | Ring/unselected only, never sole status |
| 11 | Cpu | IconCpu / CpuIcon | CR equiv.; Electron motherboard | 40/1.5 Home, 32/1.5 Sync, 20/1.5 zone | Muted→Primary; zone tile 36 Secondary | Home + Sync motherboard card, zone rows | Motherboard category; detection ≠ control |
| 12 | Dot | IconDot / DotIcon | CR equiv.; Electron unused components/ui only | — (14-16/2 only) | — | **UNUSED** (power/status dots are Ellipses + label) | Never sole status carrier |
| 13 | Fan | IconFan / FanIcon | CR equiv.; Electron header zones | 20/1.5 (slice D; was 20/2) | Primary, zone tile 36 Secondary | Zone rows (PageHelpers mirror) | Zone marker only; never implies fan control |
| 14 | Gauge | IconGauge / GaugeIcon | CR equiv.; Electron Studio speed | 18/2 | Primary, bare beside label | Studio speed row | Labels the control; no fake measurement |
| 15 | GripVertical | IconGripVertical / GripVerticalIcon | CR equiv.; Electron unused components/ui only | — (16/2 only) | — | **UNUSED** — nothing is draggable in 0.1 | Only on a genuinely draggable row |
| 16 | House | IconHome / HomeIcon | CR equiv.; Electron House nav | 20/2 sidebar, 16/2 pill | Muted→white/Primary active, nav button | Sidebar + pill nav (Home) | Active = colour + gradient, same glyph |
| 17 | Info | IconInfo / InfoIcon | CR equiv.; Electron About/zones note | 20/2 sidebar, 16/2 pill + zone LED info | Muted, nav / 28px round info button + flyout | About nav, zone LED-limit info | Info only; never warning/success |
| 18 | Keyboard | IconKeyboard / KeyboardIcon | CR equiv.; Electron peripherals | 24/1.5 trio, 32/1.5 Sync/Settings, 24/1.5 rows | Muted→Primary, tile/card | Home trio + peripheral rows, Sync, Settings | Detected category; control only if authorised |
| 19 | Layers | IconLayers / LayersIcon | CR equiv.; Electron Device Zones | 20/2 | Primary, bare beside card title | Home Device Zones header | Section marker only |
| 20 | MemoryStick | IconMemoryStick / MemoryStickIcon | CR equiv.; Electron RAM | 40/1.5 Home, 32/1.5 Sync | Muted, device card | Home + Sync RAM card | Detected only, switch disabled; never control |
| 21 | MoreHorizontal | IconMoreHorizontal / MoreHorizontalIcon | CR equiv.; Electron unused components/ui only | — (16/2 only) | — | **UNUSED** — no overflow menu exists | Only with a real overflow menu |
| 22 | Palette | IconPalette / PaletteIcon | CR equiv.; Electron Lighting Studio/colour | 20/2 nav, 16/2 pill/shortcut/apply-colour | Muted→active nav; Primary inline | Studio nav, Home shortcut, per-device apply colour | Colour/Studio identity |
| 23 | Power | IconPower / PowerIcon | CR equiv.; Electron page-header power | system 20-22/2; **actual placement 16/2** in 32px circle (MainWindow, outside slice D files — flagged) | Primary on Primary20 circle (on) / Muted on Secondary (off), power pill | Shell title row power pill | Slice D geometry r9 centre (12,12), stem (12,3)-(12,11); state = label+dot+colour |
| 24 | RefreshCw | IconRefresh + IconSync alias / RefreshIcon + SyncIcon | CR equiv.; Electron Sync nav, retry, select-all | 20/2 nav, 16/2 pill/retry/diagnostics, 20/1.5 hub tile | Muted→active nav; Primary inline | Sync Center nav, banner retry, Compatibility diagnostics, Settings profiles, Sync select-all, Home hub sync tile | Spin only during actual diagnostics; hover-180 deviation flagged above |
| 25 | Search | IconSearch / SearchIcon | CR equiv.; Electron unused components/ui only | — (16/2) | — | **UNUSED** — no search field in 0.1 | Only with a real search field |
| 26 | Settings | IconSettings / SettingsIcon | CR equiv.; Electron Settings nav | 20/2 sidebar, 16/2 pill | Muted→active, nav button | Sidebar + pill nav | Gear with centre hole |
| 27 | ShieldAlert | IconShieldAlert / ShieldAlertIcon | CR equiv.; Electron banner | 20/2 | Primary, bare in banner card | Global banner only (Safe Mode / not detected / blocked) | Warning/conflict/blocked only; centred stem+dot, never a cross |
| 28 | ShieldCheck | IconShieldCheck / ShieldCheckIcon | CR equiv.; Electron Compatibility nav | 20/2 sidebar, 16/2 pill | Muted→active, nav button | Compatibility nav only | Verified/healthy/success/protected only; centred check (8.4,11.8)-(10.8,14.2)-(15.6,9.4) |
| 29 | Sun | IconSun / SunIcon | CR equiv.; Electron brightness | 18/2 | Primary, bare beside label | Home + Studio brightness rows | Brightness (software) label companion |
| 30 | WandSparkles | IconWandSparkles / WandSparklesIcon | CR equiv.; Electron Studio header | 20/2 | Primary, bare beside header | Lighting Studio header | Effects identity; no magic/auto claim |
| 31 | X | IconX / XIcon | CR equiv.; Electron dismiss/remove | 16/2 banner, 14/2 + 16/2 Studio | Text (banner), Muted (Studio); icon button | Banner dismiss, gradient-stop remove | Red only if destructive (no current red use) |

## Native-only icons (not in the Electron 31 — kept, separate)

Same source/licence/system/a11y/test rules as above.

| Identity | Resource / mirror | Placement | Note |
|---|---|---|---|
| Mouse | IconMouse / MouseIcon | Home trio/rows, Settings | Capsule scroll wheel |
| Headphones | IconHeadphones / HeadphonesIcon | Home trio/rows, Settings | Band enters cup centres |
| RectangleHorizontal | IconRectangleHorizontal / RectangleHorizontalIcon | Peripheral rows (mirror) | Mousepad |
| Plus | IconPlus / PlusIcon | Studio add gradient stop | Add only |
| Zap | IconZap / ZapIcon | UNUSED | Quick-lighting/master; no placement invented |
| SlidersHorizontal | IconSlidersHorizontal / SlidersHorizontalIcon | Studio advanced colour | Lines broken around knobs |
| History | IconHistory / HistoryIcon | Studio recent colours | CCW arc, distinct from Refresh |
| RotateCcw | IconRotateCcw / RotateCcwIcon | Studio "Reset adjustments" chip, 16/2 Primary + 8 gap + label, chip h32, a11y name "Reset adjustments" | Slice G Native-only: not in extraction 31, not in Electron (text-only chip there); added at Dawood's request. One 300° CCW arc r9 centre (12,12), arrowhead corner on arc endpoint (4.21,7.5), bbox 3-21 both axes. Reset of the colour engine only; never a hardware/power reset claim |
| Heart | IconHeart / HeartIcon | Studio favourites | Favourite state by colour |
| TriangleAlert | IconTriangleAlert / TriangleAlertIcon | UNUSED | Generic warning; banner uses ShieldAlert |
| Sparkles | IconSparkles / SparklesIcon | UNUSED | Generic effects |
| Bookmark | IconBookmark / BookmarkIcon | UNUSED | Saved profiles |
| Droplet | IconDroplet / DropletIcon | UNUSED | Saturation |
| Blend | IconBlend / BlendIcon | UNUSED | Gradients |

Plus `IconSync`/`SyncIcon`: RefreshCw nav alias (identical
geometry to IconRefresh), counted in the 46, not a 32nd identity.

## Slice D changes + verification

- Added 9 resources + mirrors: ArrowLeft, ArrowRight,
  ChevronLeft, ChevronUp, Circle, Dot, GripVertical,
  MoreHorizontal, Search. Geometry: arrows bbox 5-19 both axes,
  45-degree heads; chevrons exact mirrors of Down/Right; Circle
  r9 = Info outer bound; dots round-cap segments on exact
  centres (Grip columns 9/15, rows 5/12/19; More x 5/12/19);
  Search lens r7.5 centre (10.5,10.5), handle (15.8,15.8)-(21,21),
  bbox 3-21 both axes. All bbox centres (12,12).
- Power: r8 centre (12,12.5) → **r9 centre (12,12)**, endpoints
  (5.11,6.21)/(18.89,6.21) at ±50 degrees, stem (12,3)-(12,11).
  At 20-22px r8 (16 units wide) read smaller than every sibling
  (Home/Info/Palette 18, Settings 19.1); r9 is 18 wide, bbox
  3-21 both axes, centre exactly (12,12).
- Zone tile icon stroke 20/2 → **20/1.5** in `PageHelpers`
  (system table); `Icon()` doc now carries the full table.
- Verification: Python parse of all 45 PathGeometries and all 45
  mirrors — **45/45, zero coordinate drift, zero rescaled arcs,
  all inside the 24 grid**; PIL contact sheet (all 45 at 72px;
  new 9 + Power + neighbours at 14/16/20/24/40px) rendered and
  read back — no crooked inner marks, dots even, Search handle
  meets the lens, Power matches Home/Info scale. Windows
  rendering/DPI NOT VERIFIED. Version 0.1 safety unchanged; no
  placement, behaviour, or hardware path was touched.
- Flagged, outside slice D files: Power placement is 16px vs
  system 20-22px (MainWindow.xaml); Refresh hover-rotate 180 in
  Settings/Sync (page code-behind). Both need their owning slice.

## Slice G (2026-12-15 — Reset / RotateCcw, Native-only)

Dawood 17:48 PKT said the reset button icon is also wrong.
Evidence: no Reset/RotateCcw in the extraction 31, Electron
"Reset engine" is a text-only h-8 chip, Native chip and mock
were text-only — nothing wrong to repair, the icon was
missing. Added `IconRotateCcw`/`RotateCcwIcon` (Native-only
#14, total 46) at his request, clean-room verified equivalent,
never claimed as original Lucide SVG (Lucide ISC; N/RGB
GPL-3.0). Geometry: 24 grid, stroke 2, round caps/joins; one
300° CCW arc r9 centre (12,12), (4.21,16.5) → (4.21,7.5);
arrowhead (4.21,3)-(4.21,7.5)-(8.71,7.5) with the corner
exactly on the arc endpoint; bbox 3-21 both axes, centre
(12,12). Placement: Studio Reset adjustments chip only (16/2
Primary, 6 gap, label 12, chip height 32 preserved, group
centred, a11y name "Reset adjustments"); mock chip same glyph
14 + 6 gap. Audit: it is the only Reset button in app+mock;
all other "reset" occurrences are preset names, explanatory
text, comments, or internal redetect/draft state. Verified:
46/46 XAML-vs-mirror parse, zero drift, inside grid; glyph
at 14/16/20/48px + chip zoom read back clean. Windows
rendering NOT VERIFIED; 0.1 safety unchanged.
