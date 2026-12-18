# Icon Repolish — 2026-12-15 18:22 PKT (Dawood)

Complaint: tile/box system perfect, but glyphs inside weird —
sidebar Home/Lighting, lighting icon still wrong; Electron icons
vs Native icons day/night difference; no weird circle/right-angle
shapes; repolish whole app; 10/10, 100/100; perfect balance,
same size everywhere (no circle small here, big there).

## Root cause
Three separate hand-drawn approximations of the same icons
(Icons.xaml, PageHelpers.cs mirrors, make_mocks.py drawing code),
each "Lucide-style" but none the true Lucide shape: palette was a
circle with dots (cookie), cable two boxes (lamp), fan a ring
with arcs (play button), gauge a flat arc, wand straight-polygon
stars, settings a polygon gear, home an oversized door. Sidebar
icons also used per-icon optical sizes (21/22/23, top nav
17/18/19), so circles literally differed place to place.

## Fix
- `tools/icon_geometry.py`: ONE canonical geometry source, all 47
  icons as true Lucide 24-grid path data (House, RefreshCw,
  Palette, ShieldCheck/Alert, Settings cog, Info, Power, Cable,
  Cpu, MemoryStick, Keyboard, Mouse, Headphones, Fan blades,
  WandSparkles, Gauge, Layers, History, Heart, Activity, Check,
  X, Plus, Chevrons, RotateCcw, Zap, Bookmark, Sun, Sliders,
  Sparkles, Droplet, Blend, TriangleAlert, RectangleHorizontal,
  arrows/circle/dot/grip/more/search/moon). Stroke 2, round
  caps/joins, dots one stroke wide everywhere.
- `tools/generate_icons.py`: generates Styles/Icons.xaml and the
  PageHelpers.cs constants from that source. Mock renderer
  imports the same file. Drift impossible by construction.
- Same size per role: sidebar 22 all, top pill 18 all, heading
  tiles 22, device cards 26/1.5, trio 24/1.5, zones 22/1.5,
  power 22, bookmark 22. Mock tile sizes matched to XAML.
- Contact sheet + page mocks re-rendered from canonical geometry
  and read back: palette/wand/fan/cable/gauge/home now read as
  the Electron Lucide glyphs at every size 14-40.

## Duotone reference adoption (18:26 PKT)
Dawood's reference image + ImGui sidebar code: white outer +
purple inner detail, Lighting = bulb with rays on purple active
tile. Adopted in WinUI geometry (no ImGui embedded): sidebar six
duotone, same language on device/studio tiles, active lavender
inner. His snippet shows LightingStudio active as the example;
app default stays Home per Electron. Mock sidebar read back:
matches reference treatment.

## Honest status
PASS: canonical geometry, generation sync (47/47 XAML=helpers),
same-size system, tests (see completion report), mock read-back.
NOT VERIFIED: Windows compile/run, real screenshot vs Electron,
animation smoothness — mocks are renders, not screenshots. No
100/100 claim is made from mocks; Dawood's PC verdict decides.
Safety/version 0.1 unchanged: ASUS only VERIFIED, ASRock
DETECTED ONLY, MS68/Model O PENDING CAPTURE zero-write, RAM/GPU
blocked.
