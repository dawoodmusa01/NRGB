#!/usr/bin/env python3
"""Canonical N/RGB icon geometry - ONE source of truth.

Dawood 2026-12-15 18:22 PKT: the tile/box system was perfect but
the glyphs inside were weird (palette read as a cookie, cable as
a lamp, fan as a play button) and sizes differed place to place.
Fix: every icon is now the true Lucide shape (the Electron
identity, lucide-react 0.446.0) on the 24-unit grid, defined
ONCE here as SVG path data and generated into all three places
that draw icons, so they can never drift apart again:

  * Styles/Icons.xaml          (tools/generate_icons.py)
  * Pages/PageHelpers.cs       (tools/generate_icons.py)
  * tools/make_mocks.py        (imports render_path below)

Geometry follows the Lucide icon designs (ISC licence; shapes
recreated as path data in this file, attribution in
Assets/ICON-MANIFEST.md). Stroke 2, round caps/joins, no fill -
exactly how Electron renders them. Dots are 0.01-unit round-cap
segments, so a dot is exactly one stroke wide everywhere (same
circle size in every place, per Dawood's same-size rule).

Only absolute M/L/H/V/C/A/Z commands are used, so the XAML
generator and the mock renderer share one tiny parser.
"""
import math

# key -> (XAML resource key, PageHelpers constant, path data)
ICONS = {
    "cpu": ("IconCpu", "CpuIcon",
        "M6 4 L18 4 A2 2 0 0 1 20 6 L20 18 A2 2 0 0 1 18 20 "
        "L6 20 A2 2 0 0 1 4 18 L4 6 A2 2 0 0 1 6 4 Z "
        "M9 9 L15 9 L15 15 L9 15 Z "
        "M15 2 L15 4 M15 20 L15 22 M9 2 L9 4 M9 20 L9 22 "
        "M2 15 L4 15 M2 9 L4 9 M20 15 L22 15 M20 9 L22 9"),
    "cable": ("IconCable", "CableIcon",
        "M7 4 L17 4 A2 2 0 0 1 19 6 L19 10 A2 2 0 0 1 17 12 "
        "L7 12 A2 2 0 0 1 5 10 L5 6 A2 2 0 0 1 7 4 Z "
        "M9.5 12 L9.5 15 L14.5 15 L14.5 12 M12 15 L12 20.5"),
    "ram": ("IconMemoryStick", "MemoryStickIcon",
        "M4 6 L20 6 A2 2 0 0 1 22 8 L22 16 A2 2 0 0 1 20 18 "
        "L4 18 A2 2 0 0 1 2 16 L2 8 A2 2 0 0 1 4 6 Z "
        "M6 12 L6.01 12 M10 12 L10.01 12 M14 12 L14.01 12 M18 12 L18.01 12 "
        "M6 18 L6 22 M10 18 L10 22 M14 18 L14 22 M18 18 L18 22 "
        "M8 2 L8 6 M12 2 L12 6 M16 2 L16 6"),
    "keyboard": ("IconKeyboard", "KeyboardIcon",
        "M4 6 L20 6 A2 2 0 0 1 22 8 L22 16 A2 2 0 0 1 20 18 "
        "L4 18 A2 2 0 0 1 2 16 L2 8 A2 2 0 0 1 4 6 Z "
        "M6 10 L6.01 10 M10 10 L10.01 10 M14 10 L14.01 10 M18 10 L18.01 10 "
        "M6 14 L6.01 14 M18 14 L18.01 14 M9 14 L15 14"),
    "mouse": ("IconMouse", "MouseIcon",
        "M12 2 L12 2 A7 7 0 0 1 19 9 L19 15 A7 7 0 0 1 12 22 "
        "A7 7 0 0 1 5 15 L5 9 A7 7 0 0 1 12 2 Z M12 6 L12 10"),
    "headphones": ("IconHeadphones", "HeadphonesIcon",
        "M3 14 L6 14 A2 2 0 0 1 8 16 L8 19 A2 2 0 0 1 6 21 L5 21 "
        "A2 2 0 0 1 3 19 L3 12 A9 9 0 0 1 21 12 L21 19 "
        "A2 2 0 0 1 19 21 L18 21 A2 2 0 0 1 16 19 L16 16 "
        "A2 2 0 0 1 18 14 L21 14"),
    "home": ("IconHome", "HomeIcon",
        "M15 21 L15 13 A1 1 0 0 0 14 12 L10 12 A1 1 0 0 0 9 13 L9 21 "
        "M3 10 A2 2 0 0 1 3.71 8.47 L10.71 2.47 A2 2 0 0 1 13.29 2.47 "
        "L20.29 8.47 A2 2 0 0 1 21 10 L21 19 A2 2 0 0 1 19 21 "
        "L5 21 A2 2 0 0 1 3 19 Z"),
    "refresh": ("IconRefresh", "RefreshIcon",
        "M3 12 A9 9 0 0 1 12 3 A9.75 9.75 0 0 1 18.74 5.74 L21 8 "
        "M21 3 L21 8 L16 8 "
        "M21 12 A9 9 0 0 1 12 21 A9.75 9.75 0 0 1 5.26 18.26 L3 16 "
        "M8 16 L3 16 L3 21"),
    "palette": ("IconPalette", "PaletteIcon",
        "M12 2 C6.5 2 2 6.5 2 12 C2 17.5 6.5 22 12 22 "
        "C12.93 22 13.65 21.25 13.65 20.31 C13.65 19.87 13.47 19.47 "
        "13.21 19.18 C12.92 18.89 12.77 18.53 12.77 18.06 "
        "A1.64 1.64 0 0 1 14.44 16.39 L16.44 16.39 "
        "C19.49 16.39 22 13.88 22 10.84 C21.97 6.01 17.46 2 12 2 Z "
        "M13.5 6.5 L13.51 6.5 M17.5 10.5 L17.51 10.5 "
        "M8.5 7.5 L8.51 7.5 M6.5 12.5 L6.51 12.5"),
    "shield-check": ("IconShieldCheck", "ShieldCheckIcon",
        "M12 3 L19.2 5.8 C19.2 12.8 16.8 17.6 12 20.8 "
        "C7.2 17.6 4.8 12.8 4.8 5.8 Z M8.6 12 L11 14.4 L15.8 9.6"),
    "shield-alert": ("IconShieldAlert", "ShieldAlertIcon",
        "M12 3 L19.2 5.8 C19.2 12.8 16.8 17.6 12 20.8 "
        "C7.2 17.6 4.8 12.8 4.8 5.8 Z M12 8 L12 12 M12 16 L12.01 16"),
    "gear": ("IconSettings", "SettingsIcon",
        "M12.22 2 L11.78 2 A2 2 0 0 0 9.78 4 L9.78 4.18 "
        "A2 2 0 0 1 8.78 5.91 L8.35 6.16 A2 2 0 0 1 6.35 6.16 "
        "L6.2 6.08 A2 2 0 0 0 3.47 6.81 L3.25 7.19 "
        "A2 2 0 0 0 3.98 9.92 L4.13 10.02 A2 2 0 0 1 5.13 11.74 "
        "L5.13 12.25 A2 2 0 0 1 4.13 13.99 L3.98 14.08 "
        "A2 2 0 0 0 3.25 16.81 L3.47 17.19 A2 2 0 0 0 6.2 17.92 "
        "L6.35 17.84 A2 2 0 0 1 8.35 17.84 L8.78 18.09 "
        "A2 2 0 0 1 9.78 19.82 L9.78 20 A2 2 0 0 0 11.78 22 "
        "L12.22 22 A2 2 0 0 0 14.22 20 L14.22 19.82 "
        "A2 2 0 0 1 15.22 18.09 L15.65 17.84 A2 2 0 0 1 17.65 17.84 "
        "L17.8 17.92 A2 2 0 0 0 20.53 17.19 L20.75 16.8 "
        "A2 2 0 0 0 20.02 14.07 L19.87 13.99 A2 2 0 0 1 18.87 12.25 "
        "L18.87 11.75 A2 2 0 0 1 19.87 10.01 L20.02 9.92 "
        "A2 2 0 0 0 20.75 7.19 L20.53 6.81 A2 2 0 0 0 17.8 6.08 "
        "L17.65 6.16 A2 2 0 0 1 15.65 6.16 L15.22 5.91 "
        "A2 2 0 0 1 14.22 4.18 L14.22 4 A2 2 0 0 0 12.22 2 Z "
        "M12 9 A3 3 0 1 0 12 15 A3 3 0 1 0 12 9 Z"),
    "info": ("IconInfo", "InfoIcon",
        "M12 2 A10 10 0 1 0 12 22 A10 10 0 1 0 12 2 Z "
        "M12 16 L12 12 M12 8 L12.01 8"),
    "power": ("IconPower", "PowerIcon",
        "M12 2 L12 12 M18.36 6.64 A9 9 0 1 1 5.64 6.64"),
    "layers": ("IconLayers", "LayersIcon",
        "M12.83 2.18 A2 2 0 0 0 11.17 2.18 L2.6 6.08 "
        "A1 1 0 0 0 2.6 7.91 L11.18 11.82 A2 2 0 0 0 12.84 11.82 "
        "L21.42 7.92 A1 1 0 0 0 21.42 6.09 Z "
        "M22 17.65 L12.83 21.81 A2 2 0 0 1 11.17 21.81 L2 17.65 "
        "M22 12.65 L12.83 16.81 A2 2 0 0 1 11.17 16.81 L2 12.65"),
    "chevron-down": ("IconChevronDown", "ChevronDownIcon",
        "M6 9 L12 15 L18 9"),
    "plus": ("IconPlus", "PlusIcon", "M5 12 L19 12 M12 5 L12 19"),
    "x": ("IconX", "XIcon", "M18 6 L6 18 M6 6 L18 18"),
    "check": ("IconCheck", "CheckIcon", "M20 6 L9 17 L4 12"),
    "activity": ("IconActivity", "ActivityIcon",
        "M22 12 L18 12 L15 21 L9 3 L6 12 L2 12"),
    "zap": ("IconZap", "ZapIcon",
        "M13 2 L3 14 L12 14 L11 22 L21 10 L12 10 Z"),
    "sun": ("IconSun", "SunIcon",
        "M12 8 A4 4 0 1 0 12 16 A4 4 0 1 0 12 8 Z "
        "M12 2 L12 4 M12 20 L12 22 M4.93 4.93 L6.34 6.34 "
        "M17.66 17.66 L19.07 19.07 M2 12 L4 12 M20 12 L22 12 "
        "M6.34 17.66 L4.93 19.07 M19.07 4.93 L17.66 6.34"),
    "gauge": ("IconGauge", "GaugeIcon",
        "M12 14 L16 10 M3.34 19 A10 10 0 1 1 20.66 19"),
    "wand": ("IconWandSparkles", "WandSparklesIcon",
        "M4 20 L16.2 7.8 M18.2 3.4 L18.2 7.4 M16.2 5.4 L20.2 5.4 "
        "M8.6 5 L8.6 7.8 M7.2 6.4 L10 6.4"),
    "sliders": ("IconSlidersHorizontal", "SlidersHorizontalIcon",
        "M21 4 L14 4 M10 4 L3 4 M21 12 L12 12 M8 12 L3 12 "
        "M21 20 L16 20 M12 20 L3 20 "
        "M14 2 L14 6 M8 10 L8 14 M16 18 L16 22"),
    "history": ("IconHistory", "HistoryIcon",
        "M3 12 A9 9 0 1 0 12 3 A9.75 9.75 0 0 0 5.26 5.74 L3 8 "
        "M3 3 L3 8 L8 8 M12 7 L12 12 L16 14"),
    "rotate-ccw": ("IconRotateCcw", "RotateCcwIcon",
        "M3 12 A9 9 0 1 0 12 3 A9.75 9.75 0 0 0 5.26 5.74 L3 8 "
        "M3 3 L3 8 L8 8"),
    "heart": ("IconHeart", "HeartIcon",
        "M12 19.8 C4.2 14.4 3.2 7.6 7.6 5.4 "
        "C10 4.2 12 6.2 12 8.2 C12 6.2 14 4.2 16.4 5.4 "
        "C20.8 7.6 19.8 14.4 12 19.8 Z"),
    "mousepad": ("IconRectangleHorizontal", "RectangleHorizontalIcon",
        "M4 6 L20 6 A2 2 0 0 1 22 8 L22 16 A2 2 0 0 1 20 18 "
        "L4 18 A2 2 0 0 1 2 16 L2 8 A2 2 0 0 1 4 6 Z"),
    "triangle-alert": ("IconTriangleAlert", "TriangleAlertIcon",
        "M21.73 18 L13.73 4 A2 2 0 0 0 10.27 4 L2.27 18 "
        "A2 2 0 0 0 4 21 L20 21 A2 2 0 0 0 21.73 18 Z "
        "M12 9 L12 13 M12 17 L12.01 17"),
    "sparkles": ("IconSparkles", "SparklesIcon",
        "M9.94 15.5 A2 2 0 0 0 8.5 14.06 L2.36 12.48 "
        "A0.5 0.5 0 0 1 2.36 11.52 L8.5 9.94 "
        "A2 2 0 0 0 9.94 8.5 L11.52 2.36 A0.5 0.5 0 0 1 12.48 2.36 "
        "L14.06 8.5 A2 2 0 0 0 15.5 9.94 L21.64 11.52 "
        "A0.5 0.5 0 0 1 21.64 12.48 L15.5 14.06 "
        "A2 2 0 0 0 14.06 15.5 L12.48 21.64 "
        "A0.5 0.5 0 0 1 11.52 21.64 Z "
        "M20 3 L20 7 M22 5 L18 5 M4 17 L4 19 M5 18 L3 18"),
    "bookmark": ("IconBookmark", "BookmarkIcon",
        "M19 21 L12 17 L5 21 L5 5 A2 2 0 0 1 7 3 L17 3 "
        "A2 2 0 0 1 19 5 Z"),
    "droplet": ("IconDroplet", "DropletIcon",
        "M12 22 A7 7 0 0 0 19 15 C19 13 18 11.1 16 9.5 "
        "C14.5 8 12.5 6 12 3 C11.5 6 9.5 8 8 9.5 "
        "C6 11.1 5 13 5 15 A7 7 0 0 0 12 22 Z"),
    "blend": ("IconBlend", "BlendIcon",
        "M9 2 A7 7 0 1 0 9 16 A7 7 0 1 0 9 2 Z "
        "M15 8 A7 7 0 1 0 15 22 A7 7 0 1 0 15 8 Z"),
    "chevron-right": ("IconChevronRight", "ChevronRightIcon",
        "M9 18 L15 12 L9 6"),
    "arrow-left": ("IconArrowLeft", "ArrowLeftIcon",
        "M12 19 L5 12 L12 5 M19 12 L5 12"),
    "arrow-right": ("IconArrowRight", "ArrowRightIcon",
        "M12 5 L19 12 L12 19 M5 12 L19 12"),
    "chevron-left": ("IconChevronLeft", "ChevronLeftIcon",
        "M15 18 L9 12 L15 6"),
    "chevron-up": ("IconChevronUp", "ChevronUpIcon",
        "M18 15 L12 9 L6 15"),
    "circle": ("IconCircle", "CircleIcon",
        "M12 2 A10 10 0 1 0 12 22 A10 10 0 1 0 12 2 Z"),
    "dot": ("IconDot", "DotIcon",
        "M11 12 A1 1 0 1 0 13 12 A1 1 0 1 0 11 12 Z"),
    "grip-vertical": ("IconGripVertical", "GripVerticalIcon",
        "M8 5 A1 1 0 1 0 10 5 A1 1 0 1 0 8 5 Z "
        "M14 5 A1 1 0 1 0 16 5 A1 1 0 1 0 14 5 Z "
        "M8 12 A1 1 0 1 0 10 12 A1 1 0 1 0 8 12 Z "
        "M14 12 A1 1 0 1 0 16 12 A1 1 0 1 0 14 12 Z "
        "M8 19 A1 1 0 1 0 10 19 A1 1 0 1 0 8 19 Z "
        "M14 19 A1 1 0 1 0 16 19 A1 1 0 1 0 14 19 Z"),
    "more-horizontal": ("IconMoreHorizontal", "MoreHorizontalIcon",
        "M4 12 A1 1 0 1 0 6 12 A1 1 0 1 0 4 12 Z "
        "M11 12 A1 1 0 1 0 13 12 A1 1 0 1 0 11 12 Z "
        "M18 12 A1 1 0 1 0 20 12 A1 1 0 1 0 18 12 Z"),
    "search": ("IconSearch", "SearchIcon",
        "M11 3 A8 8 0 1 0 11 19 A8 8 0 1 0 11 3 Z M21 21 L16.65 16.65"),
    "bulb": ("IconBulb", "BulbIcon",
        "M9.2 14.4 C7 12.4 7 6.2 12 6.2 C17 6.2 17 12.4 14.8 14.4 "
        "L14.2 16.4 L9.8 16.4 Z M10.2 18.8 L13.8 18.8"),
    "moon": ("IconMoon", "MoonIcon",
        "M15.3 4.8 A8 8 0 1 0 17.1 18.7 "
        "C11.2 16 11.2 7.6 15.3 4.8 Z"),
}
# Sync nav is the RefreshCw alias (same geometry, nav name).
ICONS["sync"] = ("IconSync", "SyncIcon", ICONS["refresh"][2])



# Duotone accent layer (Dawood reference image + ImGui sidebar
# code, 2026-12-15 18:26 PKT): white/neutral outer outline,
# purple inner detail - Home door+chimney, Sync centre spark,
# Lighting bulb filament+rays, Shield check, Settings centre,
# About i, and the same language on device/studio icons where
# an inner detail exists. Drawn over the outer geometry in
# PrimaryBrush (white/lavender on the active purple tile).
# Status semantics unchanged: warning amber, success green only
# where genuine - accent purple never replaces those.
ACCENT = {
    "home": "M9 21 L9 13 A1 1 0 0 1 10 12 L14 12 A1 1 0 0 1 15 13 L15 21 "
            "M16.5 5.0 L16.5 7.2",
    "sync": "M12 9.4 L12 14.6 M9.4 12 L14.6 12",
    "bulb": "M10.5 11 L12 13.4 L13.5 11 "
            "M12 2.2 L12 3.8 M5.6 5.2 L6.8 6.4 M18.4 5.2 L17.2 6.4 "
            "M3.4 10.6 L5.0 10.6 M19.0 10.6 L20.6 10.6",
    "shield-check": "M9 12 L11 14 L15 10",
    "gear": "M12 9 A3 3 0 1 0 12 15 A3 3 0 1 0 12 9 Z",
    "info": "M12 16 L12 12 M12 8 L12.01 8",
    "cpu": "M9 9 L15 9 L15 15 L9 15 Z",
    "cable": "M9 8 L9.01 8 M12 8 L12.01 8 M15 8 L15.01 8",
    "ram": "M6 12 L6.01 12 M10 12 L10.01 12 M14 12 L14.01 12 M18 12 L18.01 12",
    "keyboard": "M6 10 L6.01 10 M10 10 L10.01 10 M14 10 L14.01 10 "
                "M18 10 L18.01 10 M9 14 L15 14",
    "mouse": "M12 6 L12 10",
    "palette": "M13.5 6.5 L13.51 6.5 M17.5 10.5 L17.51 10.5 "
               "M8.5 7.5 L8.51 7.5 M6.5 12.5 L6.51 12.5",
    "layers": "M22 12.65 L12.83 16.81 A2 2 0 0 1 11.17 16.81 L2 12.65",
    "fan": "M10.4 12 A1.6 1.6 0 1 0 13.6 12 A1.6 1.6 0 1 0 10.4 12 Z",
    "sun": "M12 8 A4 4 0 1 0 12 16 A4 4 0 1 0 12 8 Z",
    "gauge": "M12 14 L16 10",
    "wand": "M13.2 10.8 L16.2 7.8 M18.2 3.4 L18.2 7.4 M16.2 5.4 L20.2 5.4 "
            "M8.6 5 L8.6 7.8 M7.2 6.4 L10 6.4",
    "sliders": "M14 2 L14 6 M8 10 L8 14 M16 18 L16 22",
    "history": "M12 7 L12 12 L16 14",
    "sparkles": "M20 3 L20 7 M22 5 L18 5 M4 17 L4 19 M5 18 L3 18",
}


def _fan():
    """Lucide-style fan: four identical curved blades at exact
    90-degree rotations around a small hub - no outer ring
    (the ring + arcs version read as a play button)."""
    blade = [(12, 12), (12.2, 8.6), (10.4, 5.2), (7.2, 3.6),
             (10.6, 3.1), (14.2, 5.4), (14.6, 9.2), (13.4, 11.6),
             (12, 12)]
    parts = []
    for k in range(4):
        a = k * math.pi / 2
        pts = []
        for x, y in blade:
            dx, dy = x - 12, y - 12
            pts.append((12 + dx * math.cos(a) - dy * math.sin(a),
                        12 + dx * math.sin(a) + dy * math.cos(a)))
        # two cubics: out along the leading edge, back along
        # the trailing edge
        def f(p):
            return f"{p[0]:.2f} {p[1]:.2f}"
        parts.append(
            f"M{f(pts[0])} C{f(pts[1])} {f(pts[2])} {f(pts[3])} "
            f"C{f(pts[4])} {f(pts[5])} {f(pts[8])} Z")
    parts.append("M10.4 12 A1.6 1.6 0 1 0 13.6 12 "
                 "A1.6 1.6 0 1 0 10.4 12 Z")
    return " ".join(parts)


ICONS["fan"] = ("IconFan", "FanIcon", _fan())

# Mock kind aliases -> canonical key
ALIASES = {"gear": "gear", "ram": "ram", "wand": "wand",
           "mousepad": "mousepad", "shield-check": "shield-check",
           "shield-alert": "shield-alert", "rotate-ccw": "rotate-ccw",
           "chevron-down": "chevron-down"}


def parse(data):
    """Parse absolute M/L/H/V/C/A/Z path data into subpaths of
    flattened (x, y) points in 24-grid coords. Returns list of
    (points, closed)."""
    toks = []
    i, n = 0, len(data)
    while i < n:
        ch = data[i]
        if ch in "MLHVC AZ".replace(" ", ""):
            toks.append(ch)
            i += 1
        elif ch in " \t\n,":
            i += 1
        else:
            j = i
            if data[j] in "+-":
                j += 1
            seen_dot = False
            while j < n and (data[j].isdigit()
                             or (data[j] == "." and not seen_dot)):
                seen_dot = seen_dot or data[j] == "."
                j += 1
            toks.append(float(data[i:j]))
            i = j
    subpaths, pts, closed = [], None, False
    pos = start = (0.0, 0.0)
    cmd, idx = None, 0

    def take(k):
        nonlocal idx
        vals = toks[idx:idx + k]
        idx += k
        return vals

    while idx < len(toks):
        if isinstance(toks[idx], str):
            cmd = toks[idx]
            idx += 1
            if cmd == "Z":
                if pts:
                    subpaths.append((pts, True))
                    pts = None
                pos = start
                continue
        if cmd == "M":
            x, y = take(2)
            if pts:
                subpaths.append((pts, False))
            pts = [(x, y)]
            pos = start = (x, y)
            cmd = "L"
        elif cmd == "L":
            x, y = take(2)
            pts.append((x, y))
            pos = (x, y)
        elif cmd == "H":
            (x,) = take(1)
            pts.append((x, pos[1]))
            pos = (x, pos[1])
        elif cmd == "V":
            (y,) = take(1)
            pts.append((pos[0], y))
            pos = (pos[0], y)
        elif cmd == "C":
            x1, y1, x2, y2, x, y = take(6)
            for s in range(1, 25):
                t = s / 24
                mt = 1 - t
                pts.append((
                    mt**3 * pos[0] + 3 * mt**2 * t * x1
                    + 3 * mt * t**2 * x2 + t**3 * x,
                    mt**3 * pos[1] + 3 * mt**2 * t * y1
                    + 3 * mt * t**2 * y2 + t**3 * y))
            pos = (x, y)
        elif cmd == "A":
            rx, ry, _rot, large, sweep, x, y = take(7)
            pts.extend(_arc(pos, rx, ry, large, sweep, (x, y)))
            pos = (x, y)
        else:
            raise ValueError(f"bad path command {cmd!r} in {data[:40]}")
    if pts:
        subpaths.append((pts, False))
    return subpaths


def _arc(p0, rx, ry, large, sweep, p1):
    """SVG endpoint->centre arc flattening (no x-axis rotation;
    canonical data never uses it)."""
    if rx == 0 or ry == 0 or p0 == p1:
        return [p1]
    dx, dy = (p0[0] - p1[0]) / 2, (p0[1] - p1[1]) / 2
    lam = dx * dx / (rx * rx) + dy * dy / (ry * ry)
    if lam > 1:
        rx *= math.sqrt(lam)
        ry *= math.sqrt(lam)
    num = rx * rx * ry * ry - rx * rx * dy * dy - ry * ry * dx * dx
    den = rx * rx * dy * dy + ry * ry * dx * dx
    co = math.sqrt(max(0.0, num / den))
    if bool(large) == bool(sweep):
        co = -co
    cx = co * rx * dy / ry + (p0[0] + p1[0]) / 2
    cy = -co * ry * dx / rx + (p0[1] + p1[1]) / 2

    def ang(px, py):
        return math.atan2((py - cy) / ry, (px - cx) / rx)

    a0, a1 = ang(*p0), ang(*p1)
    da = a1 - a0
    if sweep and da < 0:
        da += 2 * math.pi
    if not sweep and da > 0:
        da -= 2 * math.pi
    steps = max(8, int(abs(da) / (math.pi / 36)))
    return [(cx + rx * math.cos(a0 + da * s / steps),
             cy + ry * math.sin(a0 + da * s / steps))
            for s in range(1, steps + 1)]


def render(canvas, kind, cx, cy, size, colour, stroke=2,
           accent_colour=None):
    """Draw canonical icon `kind` centred at (cx, cy), `size`
    design px, on a make_mocks Canvas (has .line/.ellipse in
    design coords). Stroke scales exactly like Electron SVG:
    strokeWidth * size / 24."""
    key = ALIASES.get(kind, kind)
    if key not in ICONS:
        raise ValueError(f"unknown icon {kind!r}")
    scale = size / 24.0
    w = stroke * scale
    layers = [(ICONS[key][2], colour)]
    if accent_colour is not None and key in ACCENT:
        layers.append((ACCENT[key], accent_colour))
    for data, layer_colour in layers:
        for pts, closed in parse(data):
            screen = [(cx + (x - 12) * scale, cy + (y - 12) * scale)
                      for x, y in pts]
            if closed:
                screen = screen + [screen[0]]
            if len(screen) == 2 and math.dist(*screen) < w:
                mx = (screen[0][0] + screen[1][0]) / 2
                my = (screen[0][1] + screen[1][1]) / 2
                r = w / 2
                canvas.ellipse((mx - r, my - r, mx + r, my + r),
                               fill=layer_colour)
                continue
            canvas.line(screen, layer_colour, w)
            for x, y in (screen[0], screen[-1]):
                r = w / 2
                canvas.ellipse((x - r, y - r, x + r, y + r),
                               fill=layer_colour)
