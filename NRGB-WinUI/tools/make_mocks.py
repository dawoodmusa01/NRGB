#!/usr/bin/env python3
"""Generate Pass 4 layout mocks (PIL renders, NOT screenshots).

Fidelity pass: every page is laid out in DESIGN pixels copied from
the Electron reference (~/workspace/argb-app-v1.1/electron-app:
app/globals.css tokens, components/nrgb/*) at a 1280 design width,
then rendered at 1.5x. Canvas height is honest per page (the full
unscrolled page), never squeezed into 800 design px.

Scale discipline: design px x 1.5 everywhere -- card radius 12 -> 18,
1px borders -> 1.5 (drawn 2px at final size after downscale, the
closest integer), font sizes x 1.5, icon strokes 1.5 / 2 design px.
Internally we render at 3x design and downscale to 1.5x for clean
antialiasing; all coordinates below are design px.

Type: InterVariable for everything (real weights via
set_variation_by_axes: 400/500/600/700/800/900), InterVariable-Italic
black for the logo, JetBrainsMono only where Electron uses font-mono.
No DejaVu anywhere.

Each PNG carries a small MOCK label pill in the top-right corner,
over the header edge, styled unlike any UI element.

Outputs: docs/mocks/winui-<page>.png and, when the folder exists,
~/workspace/your_files/NRGB-WinUI-<Page>.png.
"""
import colorsys
import math
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).parent))
import icon_geometry as _icon_geometry  # noqa: E402

from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = pathlib.Path(__file__).resolve().parent.parent
OUT = ROOT / "docs" / "mocks"
YOUR_FILES = pathlib.Path.home() / "workspace" / "your_files"
FONT_DIR = ROOT / "Assets" / "Fonts"

K = 3.0          # internal render px per design px
FINAL = 1.5      # delivered px per design px
DESIGN_W = 1280

# Electron tokens (globals.css :root)
BG = (10, 15, 31)            # #0A0F1F background
SIDEBAR = (13, 19, 40)       # #0D1328
CARD = (17, 24, 52)          # #111834
POPOVER = (21, 29, 64)       # #151D40
SECONDARY = (26, 34, 71)     # #1A2247
ACCENT = (25, 33, 74)        # #19214A
PRIMARY = (139, 92, 246)     # #8B5CF6
PRIMARY_STRONG = (106, 60, 240)
TEXT = (244, 245, 255)       # #F4F5FF
MUTED = (138, 144, 181)      # #8A90B5
BORDER = (42, 47, 90)        # #2A2F5A
SUCCESS = (34, 197, 94)
AMBER = (251, 191, 36)       # amber-400, EXPERIMENTAL only
AMBER_300 = (252, 211, 77)
DANGER = (239, 68, 68)
WHITE = (255, 255, 255)
NAV_INACTIVE = (178, 184, 216)  # brighter than MUTED on sidebar
ICON_INACTIVE = (168, 175, 210)
BLACK = (0, 0, 0)

# Layout constants (design px)
HEADER_H = 40
SIDE_X = 12                  # floating panel inset from corner
SIDE_W = 220                 # Electron panel width
MAIN_X = 264                 # 12 inset + 220 panel + 32 main padding
MAIN_W = 984                 # 1280 - 264 - 32 right padding
MAIN_R = MAIN_X + MAIN_W     # 1248
TITLE_Y = HEADER_H + 32      # 72
TITLE_H = 70                 # 36/40 title + 4 gap + 16/26 subtitle
GAP = 24                     # main flex gap-6


def blend(fg, bg, alpha):
    return tuple(round(fg[i] * alpha + bg[i] * (1 - alpha))
                 for i in range(3))


def hexcol(s):
    return tuple(int(s[i:i + 2], 16) for i in (1, 3, 5))


_FONT_CACHE = {}


def font(size, weight=400, italic=False, mono=False):
    """InterVariable at a real weight. size is design px."""
    key = (round(size * K), weight, italic, mono)
    if key in _FONT_CACHE:
        return _FONT_CACHE[key]
    if mono:
        path = FONT_DIR / "JetBrainsMono.ttf"
    elif italic:
        path = FONT_DIR / "InterVariable-Italic.ttf"
    else:
        path = FONT_DIR / "InterVariable.ttf"
    f = ImageFont.truetype(str(path), round(size * K))
    if not mono:
        # axes: [optical size 14..32, weight 100..900]
        f.set_variation_by_axes([min(32, max(14, size)), weight])
    _FONT_CACHE[key] = f
    return f


class Canvas:
    def __init__(self, design_h, bg=BG):
        self.h = design_h
        self.img = Image.new("RGBA", (round(DESIGN_W * K),
                                      round(design_h * K)),
                             (*bg, 255))
        self.d = ImageDraw.Draw(self.img)

    # -- primitives (design px in) -------------------------------------
    def _box(self, box):
        return tuple(v * K for v in box)

    def rect(self, box, fill=None, outline=None, width=1):
        self.d.rectangle(self._box(box), fill=fill and (*fill, 255),
                         outline=outline and (*outline, 255),
                         width=max(1, round(width * K)))

    def rr(self, box, radius, fill=None, outline=None, width=1):
        radius = max(0, min(radius, (box[2] - box[0]) / 2 - width,
                            (box[3] - box[1]) / 2 - width))
        self.d.rounded_rectangle(
            self._box(box), radius=radius * K,
            fill=fill and (*fill, 255),
            outline=outline and (*outline, 255),
            width=max(1, round(width * K)))

    def line(self, pts, fill, width=1):
        self.d.line([(x * K, y * K) for x, y in pts],
                    fill=(*fill, 255), width=max(1, round(width * K)),
                    joint="curve")

    def ellipse(self, box, fill=None, outline=None, width=1):
        self.d.ellipse(self._box(box), fill=fill and (*fill, 255),
                       outline=outline and (*outline, 255),
                       width=max(1, round(width * K)))

    def arc(self, box, start, end, fill, width=2):
        self.d.arc(self._box(box), start=start, end=end,
                   fill=(*fill, 255), width=max(1, round(width * K)))

    def gradient(self, box, stops, radius=0, vertical=False,
                 diagonal=False, alpha=255):
        """Linear gradient fill clipped to a rounded rect.
        stops: [(pos0..1, colour), ...]"""
        x0, y0, x1, y1 = [round(v * K) for v in box]
        w, h = max(1, x1 - x0), max(1, y1 - y0)
        n = 256
        strip = Image.new("RGBA", (n, 1))
        px = strip.load()
        for i in range(n):
            t = i / (n - 1)
            for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
                if p0 <= t <= p1:
                    f = 0 if p1 == p0 else (t - p0) / (p1 - p0)
                    px[i, 0] = (*(round(c0[j] + (c1[j] - c0[j]) * f)
                                  for j in range(3)), alpha)
                    break
            else:
                px[i, 0] = (*stops[-1][1], alpha)
        if diagonal:
            grad = strip.resize((w + h, 1)).rotate(
                -45, expand=True).resize((w, h))
        elif vertical:
            grad = strip.resize((1, n)).resize((w, h))
        else:
            grad = strip.resize((w, h))
        if radius:
            mask = Image.new("L", (w, h), 0)
            ImageDraw.Draw(mask).rounded_rectangle(
                (0, 0, w - 1, h - 1), radius=radius * K, fill=255)
            grad.putalpha(mask.point(
                lambda a: a * alpha // 255))
        self.img.alpha_composite(grad, (x0, y0))
        self.d = ImageDraw.Draw(self.img)

    def _paste(self, layer, x, y):
        self.img.alpha_composite(layer, (round(x * K), round(y * K)))
        self.d = ImageDraw.Draw(self.img)

    def glow(self, box, radius, colour, alpha=90, blur=12, grow=2):
        """Soft coloured halo behind a rounded rect (shadow-glow)."""
        x0, y0, x1, y1 = box
        m = blur * 2 + grow + 4
        layer = Image.new("RGBA", (round((x1 - x0 + 2 * m) * K),
                                   round((y1 - y0 + 2 * m) * K)),
                          (0, 0, 0, 0))
        ImageDraw.Draw(layer).rounded_rectangle(
            ((m - grow) * K, (m - grow) * K,
             (m + (x1 - x0) + grow) * K, (m + (y1 - y0) + grow) * K),
            radius=(radius + grow) * K, fill=(*colour, alpha))
        layer = layer.filter(ImageFilter.GaussianBlur(blur * K / 2))
        self._paste(layer, x0 - m, y0 - m)

    def card_shadow(self, box, radius=12):
        # shadow-card: 0 10px 30px -12px rgb(0 0 0 / .6)
        x0, y0, x1, y1 = box
        m = 30
        layer = Image.new("RGBA", (round((x1 - x0 + 2 * m) * K),
                                   round((y1 - y0 + 2 * m) * K)),
                          (0, 0, 0, 0))
        ImageDraw.Draw(layer).rounded_rectangle(
            ((m + 2) * K, (m + 8) * K, (m + (x1 - x0) - 2) * K,
             (m + (y1 - y0) + 6) * K),
            radius=radius * K, fill=(0, 0, 0, 150))
        layer = layer.filter(ImageFilter.GaussianBlur(9 * K / 2))
        self._paste(layer, x0 - m, y0 - m)

    def card(self, box, radius=14, fill=CARD, shadow=True):
        if shadow:
            self.card_shadow(box, radius)
        self.rr(box, radius, fill=fill, outline=BORDER, width=1)

    # -- text -----------------------------------------------------------
    def text_w(self, s, size=14, weight=400, tracking=0.0, italic=False,
               mono=False):
        f = font(size, weight, italic, mono)
        if tracking:
            # text() draws tracked strings glyph by glyph (no
            # kerning), so measure exactly that way or centred
            # tracked text drifts off its axis.
            w = sum(self.d.textlength(ch, font=f) for ch in s) / K
        else:
            w = self.d.textlength(s, font=f) / K
        return w + tracking * size * max(0, len(s) - 1)

    def cap_centre(self, size, weight=400, italic=False, mono=False):
        """Measured distance from the anchor="la" origin to the
        centre of the cap-height band, in design px. This is the
        optical centre of a text line: centring the full glyph
        bbox instead would move the baseline whenever a string
        happens to contain a descender ("Apply" vs "Cancel"),
        and the old guessed 1.22em/0.11em formula put every
        label 0.11em below its button/icon axis."""
        f = font(size, weight, italic, mono)
        bb = self.d.textbbox((0, 0), "H", font=f, anchor="la")
        return (bb[1] + bb[3]) / 2 / K

    def text(self, x, y, s, size=14, weight=400, colour=TEXT,
             tracking=0.0, italic=False, mono=False, align="left",
             alpha=255):
        """y is the top of the em box. align: left/center/right."""
        f = font(size, weight, italic, mono)
        if tracking:
            total = self.text_w(s, size, weight, tracking, italic, mono)
            if align == "center":
                x -= total / 2
            elif align == "right":
                x -= total
            for ch in s:
                self.d.text((x * K, y * K), ch, font=f,
                            fill=(*colour, alpha), anchor="la")
                x += self.d.textlength(ch, font=f) / K + tracking * size
            return total
        anchor = {"left": "la", "center": "ma", "right": "ra"}[align]
        self.d.text((x * K, y * K), s, font=f, fill=(*colour, alpha),
                    anchor=anchor)
        return self.d.textlength(s, font=f) / K

    def text_line(self, x, y, lh, s, size=14, weight=400, colour=TEXT,
                  tracking=0.0, italic=False, mono=False, align="left",
                  alpha=255):
        """Text vertically centred in a line box of height lh at y:
        the measured cap-height band is centred on y + lh/2, the
        same axis icons/dots/buttons are centred on."""
        return self.text(
            x, y + lh / 2 - self.cap_centre(size, weight, italic,
                                            mono),
            s, size, weight, colour, tracking, italic, mono,
            align, alpha)

    def wrap(self, s, size, weight, max_w):
        words, lines, cur = s.split(), [], ""
        for word in words:
            trial = f"{cur} {word}".strip()
            if cur and self.text_w(trial, size, weight) > max_w:
                lines.append(cur)
                cur = word
            else:
                cur = trial
        if cur:
            lines.append(cur)
        return lines

    def paragraph(self, x, y, s, size, lh, weight, colour, max_w):
        lines = self.wrap(s, size, weight, max_w)
        for i, ln in enumerate(lines):
            self.text_line(x, y + i * lh, lh, ln, size, weight, colour)
        return len(lines) * lh

    def finish(self):
        out = self.img.convert("RGB").resize(
            (round(DESIGN_W * FINAL), round(self.h * FINAL)),
            Image.LANCZOS)
        return out


# ---------------------------------------------------------------- icons
def icon(c, kind, cx, cy, size, colour, stroke=2,
         accent_colour=None):
    """Canonical Lucide geometry (tools/icon_geometry.py) - the
    SAME path data generated into Styles/Icons.xaml and
    Pages/PageHelpers.cs, so the mock can never show a different
    glyph from the app. `size` design px, centred at cx,cy;
    stroke in 24-grid units (2 = Electron), scaled by size/24
    exactly like the SVG. Repolish 2026-12-15 18:22 PKT: the old
    hand-drawn approximations (palette cookie, cable lamp, fan
    play-button) are gone."""
    _icon_geometry.render(c, kind, cx, cy, size, colour, stroke,
                          accent_colour=accent_colour)



# ------------------------------------------------------------- controls
def logo(c, x, y, size, gradient_n=False, alpha=255):
    """N/RGB black italic, tracking-tight. y = top of line box
    (line-height 1). Returns width."""
    track = -0.025
    parts = [("N", PRIMARY), ("/", blend(MUTED, BG, 0.85)),
             ("RGB", TEXT)]
    cx = x
    for s, colour in parts:
        if gradient_n and s == "N":
            w = c.text_w(s, size, 900, track, italic=True)
            layer = Image.new("RGBA", (round((w + size * 0.3) * K),
                                       round(size * 1.3 * K)),
                              (0, 0, 0, 0))
            ImageDraw.Draw(layer).text(
                (0, (size / 2 - c.cap_centre(size, 900,
                                             italic=True)) * K), s,
                font=font(size, 900, italic=True),
                fill=(255, 255, 255, 255), anchor="la")
            strip = Image.new("RGBA", (256, 1))
            stops = [(0, hexcol("#c4b5fd")), (0.55, PRIMARY),
                     (1, PRIMARY_STRONG)]
            for i in range(256):
                t = i / 255
                for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
                    if p0 <= t <= p1:
                        f = (t - p0) / (p1 - p0)
                        strip.putpixel((i, 0), tuple(
                            round(c0[j] + (c1[j] - c0[j]) * f)
                            for j in range(3)) + (255,))
            grad = Image.new("RGBA", layer.size)
            gp = grad.load()
            for yy in range(layer.height):
                for xx in range(layer.width):
                    t = (xx + yy) / (layer.width + layer.height)
                    gp[xx, yy] = strip.getpixel(
                        (min(255, round(t * 255)), 0))
            grad.putalpha(layer.split()[3])
            c._paste(grad, cx, y)
            cx += w + track * size
        else:
            w = c.text(cx, y + size / 2
                       - c.cap_centre(size, 900, italic=True),
                       s, size, 900, colour,
                       tracking=track, italic=True, alpha=alpha)
            cx += w + track * size
    return cx - x - track * size


def mock_label(c):
    """Small corner overlay, deliberately not UI-styled."""
    s = "MOCK · render, not a screenshot"
    w = c.text_w(s, 9.5, 600, tracking=0.04) + 16
    box = (DESIGN_W - w - 10, 11, DESIGN_W - 10, 29)
    layer = Image.new("RGBA", c.img.size, (0, 0, 0, 0))
    ImageDraw.Draw(layer).rounded_rectangle(
        c._box(box), radius=9 * K, fill=(0, 0, 0, 165),
        outline=(255, 255, 255, 110), width=round(K))
    c.img.alpha_composite(layer)
    c.d = ImageDraw.Draw(c.img)
    c.text_line(DESIGN_W - 10 - w / 2, 11, 18, s, 9.5, 600, WHITE,
                tracking=0.04, align="center")


def switch(c, x, y, on, disabled=False):
    """44x24 pill, 16 knob (translate-x-6 / 1)."""
    a = 0.4 if disabled else 1.0
    fill = blend(PRIMARY if on else SECONDARY, CARD, a)
    outline = blend(PRIMARY if on else BORDER, CARD, a)
    c.rr((x, y, x + 44, y + 24), 12, fill=fill, outline=outline)
    kx = x + 24 if on else x + 4
    c.ellipse((kx, y + 4, kx + 16, y + 20),
              fill=blend(TEXT, CARD, a))



def icon_tile(c, x, y, size, kind, variant="neutral",
              icon_size=None, stroke=2):
    """Fixed square icon tile, glyph optically centred.
    variant: neutral (elevated+border), active (translucent
    white on purple row), primary (purple tint), muted."""
    r = 10 if size <= 40 else 12
    # Duotone (Dawood reference 2026-12-15 18:26): white outer
    # outline + purple inner detail on dark tiles; white +
    # lavender on the active purple tile. Muted tiles keep the
    # accent muted so detected-only never looks active.
    if variant == "active":
        fill, outline, fg = (blend(WHITE, PRIMARY, 0.24),
                             blend(WHITE, PRIMARY, 0.38), WHITE)
        accent = (233, 226, 255)
    elif variant == "primary":
        fill, outline, fg = (blend(PRIMARY, CARD, 0.14),
                             blend(PRIMARY, CARD, 0.45),
                             (230, 233, 245))
        accent = PRIMARY
    elif variant == "muted":
        fill, outline, fg = (blend(SECONDARY, CARD, 0.55),
                             blend(BORDER, CARD, 0.7), MUTED)
        accent = blend(PRIMARY, CARD, 0.55)
    else:
        fill, outline, fg = SECONDARY, BORDER, (230, 233, 245)
        accent = PRIMARY
    c.rr((x, y, x + size, y + size), r, fill=fill, outline=outline)
    icon(c, kind, x + size / 2, y + size / 2,
         icon_size or round(size * 0.58), fg, stroke=stroke,
         accent_colour=accent)
    return fg

def status_dot(c, cx, cy, status):
    """9px dot; active gets the soft-pulse halo ring."""
    if status == "active":
        c.ellipse((cx - 8, cy - 8, cx + 8, cy + 8),
                  fill=blend(SUCCESS, CARD, 0.22))
        c.ellipse((cx - 4.5, cy - 4.5, cx + 4.5, cy + 4.5),
                  fill=SUCCESS)
    elif status == "off":
        c.ellipse((cx - 4.5, cy - 4.5, cx + 4.5, cy + 4.5),
                  fill=MUTED)
    else:  # unsupported
        c.ellipse((cx - 4.5, cy - 4.5, cx + 4.5, cy + 4.5),
                  fill=BORDER)


def badge(c, x_right, cy, label, kind="grey"):
    """rounded-full border px-3 py-1 text-xs font-medium.
    kind: success / amber (EXPERIMENTAL only) / grey."""
    if kind == "success":
        fg, bg, bd = SUCCESS, blend(SUCCESS, CARD, 0.10), \
            blend(SUCCESS, CARD, 0.40)
    elif kind == "amber":
        fg, bg, bd = AMBER_300, blend(AMBER, CARD, 0.10), \
            blend(AMBER, CARD, 0.50)
    else:
        fg, bg, bd = MUTED, SECONDARY, BORDER
    w = c.text_w(label, 12, 500) + 24
    h = 26                      # fixed badge height, all pages
    c.rr((x_right - w, cy - h / 2, x_right, cy + h / 2), h / 2,
         fill=bg, outline=bd)
    c.text_line(x_right - w / 2, cy - h / 2, h, label, 12, 500, fg,
                align="center")
    return w


def slider(c, x, y, w, value, disabled=False):
    """nrgb-range: track h6 gradient primary-strong->primary to
    --val, then border; thumb 18 white with primary ring."""
    a = 0.5 if disabled else 1.0
    cy = y + 9
    # thumb travel inset by thumb radius: 0%/100% thumbs stay
    # fully inside the column and align with the value above
    x0, x1 = x + 9, x + w - 9
    c.rr((x0, cy - 3, x1, cy + 3), 3,
         fill=blend(BORDER, CARD, a))
    tx = x0 + (x1 - x0) * value / 100
    if value > 0:
        c.gradient((x0, cy - 3, tx, cy + 3),
                   [(0, blend(PRIMARY_STRONG, CARD, a)),
                    (1, blend(PRIMARY, CARD, a))], radius=3)
    c.ellipse((tx - 13, cy - 13, tx + 13, cy + 13),
              fill=blend(PRIMARY, CARD, 0.25 * a + (0 if a == 1 else 0)))
    c.ellipse((tx - 9, cy - 9, tx + 9, cy + 9),
              fill=blend(WHITE, CARD, a))


def range_control(c, x, y, w, label, value, unit="%", icon_kind=None,
                  disabled=False, hint=None):
    """Label row (14 medium + mono value) gap-3 slider [hint]."""
    a = 0.5 if disabled else 1.0
    lx = x
    if icon_kind:
        icon(c, icon_kind, x + 9, y + 10, 18,
             blend(PRIMARY, CARD, a))
        lx = x + 26
    c.text_line(lx, y, 20, label, 14, 500, blend(TEXT, CARD, a))
    c.text_line(x + w, y, 20, f"{value}{unit}", 14, 400,
                blend(MUTED, CARD, a), mono=True, align="right")
    slider(c, x, y + 32, w, value if unit == "%" else
           value / 3.6 if unit == "°" else value, disabled)
    h = 50
    if hint:
        hh = c.paragraph(x, y + 58, hint, 12, 18, 400,
                         blend(MUTED, CARD, a), w)
        h = 58 + hh
    return h


def button(c, box, label, kind="secondary", icon_kind=None,
           icon_colour=None, size=14, weight=400, disabled=False):
    """h-10/h-12 rounded-lg (r8) buttons. Primary = horizontal
    gradient primary->primary-strong + glow. Secondary = border
    only, transparent fill (Electron secondaryButtonClass)."""
    x0, y0, x1, y1 = box
    a = 0.5 if disabled else 1.0
    if kind == "primary":
        if not disabled:
            c.glow(box, 8, PRIMARY, alpha=80, blur=12)
        c.gradient(box, [(0, blend(PRIMARY, CARD, a)),
                         (1, blend(PRIMARY_STRONG, CARD, a))],
                   radius=8)
        fg = blend(WHITE, CARD, a)
    else:
        c.rr(box, 8, outline=blend(BORDER, CARD, a))
        fg = blend(TEXT, CARD, a)
    tw = c.text_w(label, size, weight)
    total = tw + (24 if icon_kind else 0)
    cx = (x0 + x1) / 2 - total / 2
    if icon_kind:
        icon(c, icon_kind, cx + 8, (y0 + y1) / 2, 16,
             icon_colour or (blend(PRIMARY, WHITE, 0.25) if kind != "primary" else fg))
        cx += 24
    c.text_line(cx, y0, y1 - y0, label, size, weight, fg)


def input_box(c, box, value, size=14, mono=False, colour=TEXT,
              fill=SECONDARY, align="left"):
    c.rr(box, 8, fill=fill, outline=BORDER)
    x = box[0] + 12 if align == "left" else (box[0] + box[2]) / 2
    c.text_line(x, box[1], box[3] - box[1], value, size, 400, colour,
                mono=mono, align=align)


def effect_select(c, x, y, w, label, dot_stops, disabled=False):
    """h-11 rounded-lg border bg-background px-3, 20px dot, chevron."""
    a = 0.5 if disabled else 1.0
    c.rr((x, y, x + w, y + 44), 8, fill=blend(BG, CARD, a),
         outline=blend(BORDER, CARD, a))
    if len(dot_stops) == 1 and dot_stops[0] is not None:
        c.ellipse((x + 12, y + 12, x + 32, y + 32),
                  fill=blend(dot_stops[0], CARD, a))
    elif len(dot_stops) > 1:
        # gradient dot clipped to circle
        disc = Image.new("RGBA", (round(20 * K), round(20 * K)),
                         (0, 0, 0, 0))
        strip = Image.new("RGBA", (256, 1))
        for i in range(256):
            t = i / 255 * (len(dot_stops) - 1)
            j = min(int(t), len(dot_stops) - 2)
            f = t - j
            strip.putpixel((i, 0), tuple(
                round(dot_stops[j][m]
                      + (dot_stops[j + 1][m] - dot_stops[j][m]) * f)
                for m in range(3)) + (255,))
        disc = strip.resize(disc.size)
        mask = Image.new("L", disc.size, 0)
        ImageDraw.Draw(mask).ellipse(
            (0, 0, disc.width - 1, disc.height - 1), fill=255)
        disc.putalpha(mask)
        if disabled:
            disc.putalpha(disc.split()[3].point(lambda v: v // 2))
        c.img.alpha_composite(disc, (round((x + 12) * K),
                                     round((y + 12) * K)))
        c.d = ImageDraw.Draw(c.img)
    else:
        # rainbow-ring conic approx: hue wheel disc
        disc = Image.new("RGBA", (round(20 * K), round(20 * K)),
                         (0, 0, 0, 0))
        dd = ImageDraw.Draw(disc)
        ring = [hexcol(s) for s in
                ("#ff0000", "#ffd400", "#00e65c", "#00e5ff",
                 "#0057ff", "#a020f0", "#ff4fa3", "#ff0000")]
        for i in range(72):
            t = i / 72 * (len(ring) - 1)
            j = int(t)
            f = t - j
            col = tuple(round(ring[j][m] + (ring[j + 1][m]
                                            - ring[j][m]) * f)
                        for m in range(3))
            dd.pieslice((0, 0, disc.width - 1, disc.height - 1),
                        i * 5 - 90, i * 5 - 84, fill=(*col, 255))
        if disabled:
            disc.putalpha(disc.split()[3].point(lambda v: v // 2))
        c.img.alpha_composite(disc, (round((x + 12) * K),
                                     round((y + 12) * K)))
        c.d = ImageDraw.Draw(c.img)
    c.text_line(x + 44, y, 44, label, 14, 400, blend(TEXT, CARD, a))
    icon(c, "chevron-down", x + w - 22, y + 22, 18,
         blend(ICON_INACTIVE, CARD, a))


SWATCHES = ["#ff0000", "#ff7a00", "#ffff00", "#00e65c", "#00e5ff",
            "#0057ff", "#a020f0", "#ff4fa3"]


def swatch_row(c, x, y, selected="#a020f0", size=36, gap=10,
               disabled=False):
    """Quick-lighting swatches h-9 w-9 gap-2.5 + custom + hex."""
    a = 0.5 if disabled else 1.0
    cx = x
    for s in SWATCHES:
        col = blend(hexcol(s), CARD, a)
        if s == selected and not disabled:
            c.ellipse((cx - 3, y - 3, cx + size + 3, y + size + 3),
                      outline=blend(PRIMARY, CARD, 0.5), width=2)
            c.ellipse((cx, y, cx + size, y + size), fill=col,
                      outline=PRIMARY)
        else:
            c.ellipse((cx, y, cx + size, y + size), fill=col,
                      outline=blend(BORDER, CARD, a))
        cx += size + gap
    # custom colour circle; hex wraps below when the row is full
    # (Electron flex-wrap at this column width)
    c.ellipse((cx, y, cx + size, y + size),
              fill=blend(hexcol(selected), CARD, a),
              outline=blend(BORDER, CARD, a))
    c.text_line(x, y + size + 10, 20, selected.upper(), 14, 400,
                blend(MUTED, CARD, a), mono=True)
    return size + 30


RAINBOW_STOPS = [(0, hexcol("#ff0000")), (0.14, hexcol("#ff7a00")),
                 (0.28, hexcol("#ffd400")), (0.42, hexcol("#00e65c")),
                 (0.56, hexcol("#00e5ff")), (0.7, hexcol("#0057ff")),
                 (0.84, hexcol("#a020f0")), (0.93, hexcol("#ff4fa3")),
                 (1, hexcol("#ff0000"))]


def led_preview_card(c, x, y, w, effect="Rainbow Wave",
                     state="Synced", enabled=True, gradient=None):
    """Card p-6 gap-5: header row + stage py-2 (18 cells, gap 8,
    reflection 18 at opacity .3 mask-faded). Returns height."""
    h = 148
    c.card((x, y, x + w, y + h))
    ix, iw = x + 24, w - 48
    icon(c, "activity", ix + 8, y + 24 + 10, 16,
         PRIMARY if enabled else MUTED)
    c.text_line(ix + 24, y + 24, 20, "LIVE LIGHTING PREVIEW", 13,
                500, MUTED, tracking=0.18)
    c.text_line(ix + iw, y + 24, 20,
                f"Preview · {effect} · {state}", 12, 400, MUTED,
                mono=True, align="right")
    # stage: 36 cells, max 18px, gap 6, justify-between
    sy = y + 24 + 20 + 20 + 8
    cells = 36
    cell = min(18, (iw - (cells - 1) * 6) / cells)
    total = cells * cell + (cells - 1) * 6
    sx = ix + (iw - total) / 2
    colours = []
    for i in range(cells):
        if not enabled:
            colours.append(SECONDARY)
        elif gradient:
            t = i / (cells - 1)
            c0, c1 = gradient
            colours.append(tuple(round(c0[j] + (c1[j] - c0[j]) * t)
                                 for j in range(3)))
        else:
            r, g, b = colorsys.hsv_to_rgb(i / cells, 1.0, 1.0)
            colours.append((round(r * 255), round(g * 255),
                            round(b * 255)))
    # glow pass
    if enabled:
        layer = Image.new("RGBA", c.img.size, (0, 0, 0, 0))
        ld = ImageDraw.Draw(layer)
        for i, col in enumerate(colours):
            cx0 = sx + i * (cell + 6)
            ld.rounded_rectangle(c._box((cx0, sy, cx0 + cell,
                                         sy + cell)),
                                 radius=4 * K, fill=(*col, 150))
        layer = layer.filter(ImageFilter.GaussianBlur(6 * K / 2))
        c.img.alpha_composite(layer)
        c.d = ImageDraw.Draw(c.img)
    for i, col in enumerate(colours):
        cx0 = sx + i * (cell + 6)
        c.rr((cx0, sy, cx0 + cell, sy + cell), 4, fill=col)
    # reflection: scaleY(-1), opacity .3, mask to transparent 90%
    ry = sy + cell + 8
    for i, col in enumerate(colours):
        cx0 = sx + i * (cell + 6)
        for row in range(12):
            f = row / 12
            a = 0.3 * (1 - f / 0.9) if f < 0.9 else 0
            if a <= 0:
                continue
            seg = cell / 12
            c.rect((cx0, ry + row * seg, cx0 + cell,
                    ry + (row + 1) * seg + 0.5),
                   fill=blend(col, CARD, a))
    return h



def power_control(c, x_right, y, state):
    """Lighting Power Control (Dawood master directive
    2026-12-15 17:44 PKT; overrides the old full pill).

    Dedicated component: height 46, min-width 116, icon 21,
    gap 10, padding 15, radius 11 (not a pill), border 1,
    dark-purple, no glow/neon, no switch-in-button, no status
    dot. Icon+label group centred on both axes of the box.
    States: "on" Lighting On (restrained purple), "off"
    Lighting Off (neutral), "pending-on"/"pending-off"
    Turning On.../Turning Off..., "error-on"/"error-off"
    restores the confirmed label with a Retry affordance.
    """
    labels = {"on": "Lighting On", "off": "Lighting Off",
              "pending-on": "Turning On…",
              "pending-off": "Turning Off…",
              "error-on": "Lighting On · Retry",
              "error-off": "Lighting Off · Retry"}
    label = labels[state]
    h, icon_size, gap, pad = 46, 21, 10, 15
    tw = c.text_w(label, 14, 500)
    w = max(116, pad + icon_size + gap + tw + pad)
    x = x_right - w
    if state == "on":
        fill = blend(PRIMARY, CARD, 0.16)
        border = blend(PRIMARY, BORDER, 0.55)
        fg, icon_fg = TEXT, blend(PRIMARY, WHITE, 0.18)
    elif state.startswith("error"):
        fill, border = CARD, blend(DANGER, BORDER, 0.45)
        fg, icon_fg = blend(TEXT, MUTED, 0.6), MUTED
    elif state.startswith("pending"):
        fill, border = CARD, BORDER
        fg, icon_fg = MUTED, MUTED
    else:  # off, neutral
        fill, border = CARD, BORDER
        fg, icon_fg = blend(TEXT, MUTED, 0.55), MUTED
    c.rr((x, y, x + w, y + h), 11, fill=fill, outline=border,
         width=1)
    group_w = icon_size + gap + tw
    gx = x + (w - group_w) / 2
    icon(c, "power", gx + icon_size / 2, y + h / 2, icon_size,
         icon_fg)
    c.text_line(gx + icon_size + gap, y, h, label, 14, 500, fg)
    return w


# ---------------------------------------------------------------- shell
NAV = [("Home", "home"), ("Sync Center", "refresh"),
       ("Lighting Studio", "bulb"),
       ("Compatibility", "shield-check"), ("Settings", "gear"),
       ("About", "info")]


def shell(c, active, title, subtitle, banner=None,
          effect="Rainbow Wave", synced="1 of 1 synced",
          power_on=True, preview_gradient=None):
    """Header h-40, floating sidebar panel inset 12 from the
    corner (220 wide, radius 16, full border, padding 20),
    title row. Nav rows 48 high radius 12, spacing 6, fixed
    36x36 icon tiles radius 10, 22px icons, label gap 12,
    15px labels. Logo / preview / sync share the 32..212
    column (panel x12 + p-5 20)."""
    c.rect((0, 0, DESIGN_W, HEADER_H), fill=SIDEBAR)
    lx = 16
    w = c.text(lx, 20 - c.cap_centre(16, 900, italic=True),
               "N/", 16, 900, PRIMARY, tracking=-0.025, italic=True)
    lx += w + 8
    w = c.text_line(lx, 0, HEADER_H, "N/RGB", 14, 600, TEXT,
                    tracking=-0.025)
    lx += w + 8
    c.text_line(lx, 0, HEADER_H, "Neuro Engine", 12, 400, MUTED)
    c.rr((SIDE_X, HEADER_H + 12, SIDE_X + SIDE_W, c.h - 12), 16,
         fill=SIDEBAR, outline=BORDER)
    SX, SW = SIDE_X + 20, SIDE_W - 40  # 32..212
    ly = HEADER_H + 12 + 16
    logo(c, SX + 8, ly, 36)
    c.text_line(SX + 8, ly + 40, 16, "Unified lighting control", 12,
                400, MUTED)
    ny = ly + 40 + 16 + 28
    for label, kind in NAV:
        if label == active:
            c.glow((SX, ny, SX + SW, ny + 48), 12, PRIMARY,
                   alpha=85, blur=12)
            c.gradient((SX, ny, SX + SW, ny + 48),
                       [(0, PRIMARY), (1, PRIMARY_STRONG)], radius=12)
            icon_tile(c, SX + 6, ny + 6, 36, kind, "active", 22)
            c.text_line(SX + 6 + 36 + 12, ny, 48, label, 15, 600,
                        WHITE)
        else:
            icon_tile(c, SX + 6, ny + 6, 36, kind, "neutral", 22)
            c.text_line(SX + 6 + 36 + 12, ny, 48, label, 15, 500,
                        NAV_INACTIVE)
        ny += 48 + 6
    sync_h = 84
    cluster_h = 96 + 12 + 16 + 12 + sync_h
    by = c.h - 12 - 20 - cluster_h
    if power_on:
        if preview_gradient:
            c.gradient((SX, by, SX + SW, by + 96),
                       [(0, preview_gradient[0]),
                        (1, preview_gradient[1])], radius=12)
        else:
            c.gradient((SX, by, SX + SW, by + 96), RAINBOW_STOPS,
                       radius=12)
    else:
        c.rr((SX, by, SX + SW, by + 96), 12, fill=SECONDARY)
    c.rr((SX, by, SX + SW, by + 96), 12, outline=BORDER)
    cap_y = by + 96 + 12
    w = c.text_line(SX, cap_y, 16, "PREVIEW OF", 11, 500, MUTED,
                    tracking=0.14)
    name = effect if power_on else "Off"
    gx = SX + w + 6
    layer = Image.new("RGBA", c.img.size, (0, 0, 0, 0))
    ImageDraw.Draw(layer).text(
        (gx * K, (cap_y + 8 - c.cap_centre(13, 600)) * K),
        name, font=font(13, 600), fill=(255, 255, 255, 255),
        anchor="la")
    grad = Image.new("RGBA", (256, 1))
    stops = [(0, hexcol("#c4b5fd")), (0.5, hexcol("#f0abfc")),
             (1, hexcol("#fda4af"))]
    for i in range(256):
        t = i / 255
        for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
            if p0 <= t <= p1:
                f = (t - p0) / (p1 - p0)
                grad.putpixel((i, 0), tuple(
                    round(c0[j] + (c1[j] - c0[j]) * f)
                    for j in range(3)) + (255,))
    grad = grad.resize(c.img.size)
    grad.putalpha(layer.split()[3])
    c.img.alpha_composite(grad)
    c.d = ImageDraw.Draw(c.img)
    sy = cap_y + 16 + 12
    c.rr((SX, sy, SX + SW, sy + sync_h), 12, fill=CARD,
         outline=BORDER)
    c.text_line(SX + 14, sy + 12, 16, "Sync status", 12, 400, MUTED)
    c.text_line(SX + 14, sy + 32, 20, synced, 14, 500, TEXT)
    c.text_line(SX + 14, sy + 56, 16, "v0.1 · ASUS only", 12, 400,
                MUTED, mono=True)
    c.glow((MAIN_X, TITLE_Y, MAIN_X + 4, TITLE_Y + TITLE_H), 2,
           PRIMARY, alpha=90, blur=8, grow=1)
    c.rr((MAIN_X, TITLE_Y, MAIN_X + 4, TITLE_Y + TITLE_H), 2,
         fill=PRIMARY)
    c.text_line(MAIN_X + 20, TITLE_Y, 40, title, 36, 700, TEXT,
                tracking=-0.025)
    c.text_line(MAIN_X + 20, TITLE_Y + 44, 26, subtitle, 16, 400,
                MUTED)
    power_control(c, MAIN_R, TITLE_Y, "on" if power_on else "off")
    y = TITLE_Y + TITLE_H + GAP
    if banner:
        y = banner_card(c, y, banner[0], banner[1],
                        retry=banner[2] if len(banner) > 2 else True)
        y += GAP
    return y

def banner_card(c, y, title, detail, retry=True):
    """Shield in a centred 40 tile, text column, Retry fixed
    width and vertically centred on the same axis."""
    retry_w = 176 if retry else 0
    text_x = MAIN_X + 16 + 40 + 14
    text_w = MAIN_R - 16 - (retry_w + 16 if retry else 0) - text_x
    lines = c.wrap(detail, 13, 400, text_w)
    text_h = 20 + 2 + len(lines) * 20
    h = max(84, 32 + text_h)
    c.card((MAIN_X, y, MAIN_R, y + h))
    icon_tile(c, MAIN_X + 16, y + (h - 40) / 2, 40,
              "shield-alert", "primary", 22)
    ty = y + (h - text_h) / 2
    c.text_line(text_x, ty, 20, title, 14, 600, TEXT)
    for i, ln in enumerate(lines):
        c.text_line(text_x, ty + 22 + i * 20, 20, ln, 13, 400, MUTED)
    if retry:
        button(c, (MAIN_R - 16 - retry_w, y + (h - 40) / 2,
                   MAIN_R - 16, y + (h + 40) / 2), "Retry detection",
               icon_kind="refresh")
    return y + h

SAFE_BANNER = ("Safe mode is on",
               "Another lighting app or vendor service may be "
               "controlling this device. Close it fully, then "
               "check again. Lighting commands are paused until "
               "the conflict is resolved.", True)


# ----------------------------------------------------------------- home
def device_card(c, x, y, w, name, subtitle, status, status_label,
                kind, supported=True, on=True, disabled=False):
    """p-4 pl-5 gap-3, accent 3 flush left full height (clipped by
    card radius), bare icon 40 stroke 1.5, name 17 bold, subtitle
    13, dot 9 + status 13, switch 44x24. No badge pill, no tile."""
    h = 156
    a = 0.7 if not supported else 1.0
    c.card((x, y, x + w, y + h),
           fill=blend(CARD, BG, a) if not supported else CARD)
    # accent bar flush, clipped to rounded card
    layer = Image.new("RGBA", c.img.size, (0, 0, 0, 0))
    ld = ImageDraw.Draw(layer)
    ld.rounded_rectangle(c._box((x, y, x + w, y + h)), radius=12 * K,
                         fill=(255, 255, 255, 255))
    bar = Image.new("RGBA", c.img.size, (0, 0, 0, 0))
    ImageDraw.Draw(bar).rectangle(
        c._box((x, y, x + 3, y + h)),
        fill=(*(PRIMARY if status == "active" else BORDER), 255))
    bar.putalpha(Image.composite(
        bar.split()[3], Image.new("L", c.img.size, 0),
        layer.split()[3]))
    c.img.alpha_composite(bar)
    c.d = ImageDraw.Draw(c.img)
    c.rr((x, y, x + w, y + h), 12, outline=BORDER)
    # 48 tile + toggle share one baseline (centre y+40)
    icon_tile(c, x + 20, y + 16, 48, kind,
              "primary" if supported else "muted", 26, stroke=1.5)
    switch(c, x + w - 20 - 44, y + 28, on,
           disabled=disabled or not supported)
    c.text_line(x + 20, y + 76, 22, name, 17, 700,
                blend(TEXT, CARD, a))
    sub = subtitle
    while c.text_w(sub, 13) > w - 36 and len(sub) > 4:
        sub = sub[:-2]
    if sub != subtitle:
        sub = sub.rstrip() + "…"
    c.text_line(x + 20, y + 100, 18, sub, 13, 400,
                blend(MUTED, CARD, a))
    status_dot(c, x + 20 + 4.5, y + 126 + 9, status)
    c.text_line(x + 20 + 9 + 8, y + 126, 18, status_label, 13, 400,
                TEXT if status == "active" else MUTED)
    return h


def peripheral_hub(c, x, y, w):
    """Collapsed hub: trio 44 tiles, title, dot+status+detail,
    sync chip, chevron circle 36, accent 3 flush."""
    h = 76
    c.card((x, y, x + w, y + h))
    layer = Image.new("RGBA", c.img.size, (0, 0, 0, 0))
    ImageDraw.Draw(layer).rounded_rectangle(
        c._box((x, y, x + w, y + h)), radius=12 * K,
        fill=(255, 255, 255, 255))
    bar = Image.new("RGBA", c.img.size, (0, 0, 0, 0))
    ImageDraw.Draw(bar).rectangle(c._box((x, y, x + 3, y + h)),
                                  fill=(*PRIMARY, 255))
    bar.putalpha(Image.composite(bar.split()[3],
                                 Image.new("L", c.img.size, 0),
                                 layer.split()[3]))
    c.img.alpha_composite(bar)
    c.d = ImageDraw.Draw(c.img)
    c.rr((x, y, x + w, y + h), 12, outline=BORDER)
    tx = x + 20
    for kind, found in (("keyboard", True), ("mouse", True),
                        ("headphones", False)):
        icon_tile(c, tx, y + 16, 44, kind,
                  "primary" if found else "muted", 24, stroke=1.5)
        tx += 44 + 8
    tx += 8
    c.text_line(tx, y + 16, 22, "Keyboard · Mouse · Headphones", 17,
                700, TEXT)
    status_dot(c, tx + 4.5, y + 42 + 9, "unsupported")
    c.text_line(tx + 17, y + 42, 18, "Detected", 13, 500, MUTED)
    dw = c.text_w("Detected", 13, 500)
    c.text_line(tx + 17 + dw + 8, y + 42, 18,
                "2 devices detected — Bloody MS68, "
                "Glorious Model O (wired)", 13, 400, MUTED)
    # chevron circle
    c.ellipse((x + w - 16 - 36, y + 20, x + w - 16, y + 56),
              fill=SECONDARY, outline=BORDER)
    icon(c, "chevron-down", x + w - 16 - 18, y + 38, 16, MUTED)
    return h


def quick_lighting(c, x, y, w, disabled=False):
    """Card p-6 gap-5."""
    h = 432
    c.card((x, y, x + w, y + h))
    ix, iw = x + 24, w - 48
    cy = y + 24
    c.text_line(ix, cy, 36, "Quick lighting", 22, 700, TEXT)
    bw = 148
    button(c, (ix + iw - bw, cy - 2, ix + iw, cy + 38),
           "Lighting Studio", icon_kind="palette", size=12,
           disabled=disabled)
    cy += 36 + 20
    c.text_line(ix, cy, 20, "Effect", 14, 500, TEXT)
    effect_select(c, ix, cy + 28, iw, "Rainbow Wave", [None],
                  disabled=disabled)
    cy += 28 + 44 + 20
    c.text_line(ix, cy, 20, "Colour", 14, 500, TEXT)
    swatch_row(c, ix, cy + 32, disabled=disabled)
    cy += 32 + 66 + 20
    range_control(c, ix, cy, iw, "Brightness (software)", 100,
                  icon_kind="sun", disabled=disabled)
    cy += 50 + 20
    button(c, (ix, cy, ix + iw, cy + 48), "Apply to devices",
           kind="primary", icon_kind="check", size=16, weight=500,
           disabled=disabled)
    return h


def device_zones(c, x, y, w, disabled=False):
    """40 tiles; fixed right columns: status(dot+label) 104,
    LEDs label 34, input 64, info 28 -- same x every row."""
    desc = ("The Motherboard row covers the ARGB headers when the "
            "board has no onboard lights of its own, so they switch "
            "together. Set a header LED count to match your fan "
            "chain.")
    desc_h = len(c.wrap(desc, 13, 400, w - 48)) * 21
    rows = [("Motherboard", "ASUS TUF B850M-E", "cpu",
             "active", "Synced", None),
            ("ARGB Header 1", "60 LEDs configured", "fan",
             "active", "Synced", "60"),
            ("ARGB Header 2", "60 LEDs configured", "fan",
             "off", "Selected", "60"),
            ("ARGB Header 3", "LED count not set", "fan",
             "off", "Not selected", "60")]
    row_h = 68
    h = 24 + 33 + 14 + desc_h + 10 + len(rows) * row_h + 16
    c.card((x, y, x + w, y + h))
    ix, iw = x + 24, w - 48
    icon_tile(c, ix, y + 20, 40, "layers", "primary", 22)
    c.text_line(ix + 52, y + 20, 40, "Device Zones", 22, 700, TEXT)
    c.paragraph(ix, y + 24 + 40 + 12, desc, 13, 21, 400, MUTED, iw)
    ry = y + 24 + 40 + 12 + desc_h + 10
    # fixed columns (right edge = ix+iw)
    info_x = ix + iw - 24
    input_x = info_x - 6 - 56
    leds_x = input_x - 6 - 28          # right-aligned label col
    status_x = leds_x - 8 - 112         # dot at status_x+5
    for i, (name, detail, kind, status, label, leds) in enumerate(rows):
        if i:
            c.line([(ix + 52, ry), (ix + iw, ry)],
                   blend(BORDER, CARD, 0.55), 1)
        cy = ry + row_h / 2
        icon_tile(c, ix, cy - 20, 40, kind,
                  "muted" if disabled else "primary", 22, stroke=1.5)
        if disabled:
            status, label = "off", "Off"
        c.text_line(ix + 52, cy - 22, 22, name, 16, 500, TEXT)
        det = detail
        max_det = status_x - 12 - (ix + 52)
        while c.text_w(det, 13) > max_det and len(det) > 4:
            det = det[:-2]
        if det != detail:
            det = det.rstrip() + "…"
        c.text_line(ix + 52, cy + 2, 18, det, 13, 400, MUTED)
        status_dot(c, status_x + 5, cy, status)
        c.text_line(status_x + 18, cy - 9, 18, label, 13, 400, MUTED)
        if leds is not None:
            c.text_line(leds_x + 28, cy - 10, 20, "LEDs", 12, 400,
                        MUTED, align="right")
            input_box(c, (input_x, cy - 16, input_x + 56, cy + 16),
                      leds, mono=True, align="center")
            icon(c, "info", info_x + 12, cy, 18, ICON_INACTIVE)
        ry += row_h
    return h

def home_content(c, y, disabled=False):
    y += led_preview_card(
        c, MAIN_X, y, MAIN_W,
        state="Paused" if disabled else "Synced",
        enabled=not disabled) + GAP
    cw = (MAIN_W - 32) / 3
    st, lab = ("off", "Off") if disabled else ("active", "Synced")
    cards = [("Motherboard", "ASUS TUF GAMING B850M-E WIFI",
              st, lab, "cpu", True, True),
             ("ARGB Headers", "3 headers detected · 60 LEDs "
              "configured", st, lab, "cable", True, True),
             ("RAM", "G.Skill Trident Z5 Neo", "unsupported",
              "DETECTED ONLY",
              "ram", False, False)]
    for i, (name, sub, st, lab, kind, sup, on) in enumerate(cards):
        device_card(c, MAIN_X + i * (cw + 16), y, cw, name, sub, st,
                    lab, kind, supported=sup, on=on and not disabled,
                    disabled=disabled)
    y += 156 + 16
    y += peripheral_hub(c, MAIN_X, y, MAIN_W) + GAP
    half = (MAIN_W - 24) / 2
    qh = quick_lighting(c, MAIN_X, y, half, disabled=disabled)
    zh = device_zones(c, MAIN_X + half + 24, y, half,
                      disabled=disabled)
    return y + max(qh, zh)


# --------------------------------------------------------------- studio
PRESETS = [("Purple Haze", ["#a020f0", "#ff4fa3"]),
           ("Ocean", ["#0057ff", "#00e5ff"]),
           ("Sunset", ["#ff0000", "#ff7a00", "#ffd400"]),
           ("Forest", ["#00e65c", "#00e5ff"])]


def chip(c, x, y, label, active=False, mini_stops=None, h=36,
         icon_kind=None):
    """h-9 rounded-lg border px-3 text-sm chip; optional 32x12
    gradient mini-bar. icon_kind adds a 14px icon + 6 gap
    before the label (slice G reset chip, matching Native
    14/2 icon + 6 gap); the chip width grows by exactly
    icon+gap, so icon+label stay centred as one group
    between the 12px paddings, vertically on y+h/2."""
    w = (12 + c.text_w(label, 14) + 12 + (40 if mini_stops else 0)
         + (20 if icon_kind else 0))
    c.rr((x, y, x + w, y + h), 8,
         fill=ACCENT if active else None,
         outline=PRIMARY if active else BORDER)
    tx = x + 12
    if icon_kind:
        icon(c, icon_kind, tx + 7, y + h / 2, 14, PRIMARY)
        tx += 20
    if mini_stops:
        stops = [(i / (len(mini_stops) - 1), hexcol(s))
                 for i, s in enumerate(mini_stops)]
        c.gradient((tx, y + h / 2 - 6, tx + 32, y + h / 2 + 6),
                   stops, radius=6)
        tx += 40
    c.text_line(tx, y, h, label, 14, 400, TEXT if active else MUTED)
    return w


def colour_engine(c, x, y, w):
    """Nested panel: rounded-xl border bg-secondary/40 p-4 gap-5."""
    panel_bg = blend(SECONDARY, CARD, 0.4)
    ix, iw = x + 16, w - 32
    # measure: title25 + sliders200 + presets32 + editor260
    #          + calibration218, gaps 5x20, padding 32
    h = 32 + 25 + 20 + 200 + 20 + 32 + 20 + 260 + 20 + 218
    c.rr((x, y, x + w, y + h), 12, fill=panel_bg, outline=BORDER)
    cy = y + 16
    icon(c, "sliders", ix + 10, cy + 12, 20, PRIMARY)
    c.text_line(ix + 28, cy, 25, "Advanced Colour Engine", 17, 700,
                TEXT)
    cy += 25 + 20
    col_w = (iw - 20) / 2
    sliders = [("Hue", 0, "°",
                "Rotates every colour around the wheel. 0° is the "
                "colour as picked.", False),
               ("Saturation", 50, "%",
                "Colour depth in OKLCH. 50% is neutral, 0% is grey, "
                "100% is double depth.", False),
               ("Lightness", 50, "%",
                "Perceived lightness (OKLCH). 50% is neutral; the "
                "hue stays recognisable at both ends.", False),
               ("Illumination Output", 100, "%",
                "Not available: this controller has no separate "
                "hardware output control. Brightness above is the "
                "real output scale.", True)]
    for i, (label, val, unit, hint, dis) in enumerate(sliders):
        sx = ix + (i % 2) * (col_w + 20)
        sy = cy + (i // 2) * 110
        range_control(c, sx, sy, col_w, label, val, unit=unit,
                      disabled=dis, hint=hint)
    cy += 200 + 20
    # saturation presets + reset
    c.text_line(ix, cy, 32, "Saturation presets", 12, 400, MUTED)
    cx = ix + c.text_w("Saturation presets", 12) + 8
    for name in ("Muted", "Natural", "Vivid", "Max"):
        cx += chip(c, cx, cy, name, active=(name == "Natural"),
                   h=32) + 8
    chip(c, cx, cy, "Reset adjustments", h=32, icon_kind="rotate-ccw")
    cy += 32 + 20
    # colour editor
    icon(c, "palette", ix + 8, cy + 10, 16, PRIMARY)
    c.text_line(ix + 24, cy, 20, "Colour editor", 14, 600, TEXT)
    cy += 20 + 12
    c.ellipse((ix, cy + 6, ix + 40, cy + 46), fill=hexcol("#a020f0"),
              outline=BORDER)
    c.text_line(ix + 52, cy, 16, "HEX", 12, 400, MUTED)
    input_box(c, (ix + 52, cy + 18, ix + 52 + 112, cy + 58),
              "#A020F0", mono=True)
    bw = 132
    button(c, (ix + 52 + 112 + 12, cy + 18, ix + 52 + 112 + 12 + bw,
               cy + 58), "Favourite", icon_kind="heart", size=12)
    c.text_line(ix + 52 + 112 + 12 + bw + 12, cy + 18, 40,
                "EFFECTIVE #A020F0", 12, 400, MUTED, mono=True)
    cy += 56 + 12
    fields = [("R", "160"), ("G", "32"), ("B", "240"),
              ("HSV H", "280"), ("HSV S%", "87"), ("HSV V%", "94"),
              ("HSL H", "280"), ("HSL S%", "89"), ("HSL L%", "53"),
              ("OKLCH L%", "55"), ("OKLCH C", "0.29"),
              ("OKLCH H", "305")]
    fw = (iw - 5 * 12) / 6
    for i, (label, val) in enumerate(fields):
        fx = ix + (i % 6) * (fw + 12)
        fy = cy + (i // 6) * 64
        c.text_line(fx, fy, 16, label, 12, 400, MUTED)
        input_box(c, (fx, fy + 20, fx + fw, fy + 56), val, mono=True)
    cy += 116 + 12
    chip(c, ix, cy, "Save gradient as palette", h=32)
    cy += 32 + 20
    # calibration
    icon(c, "history", ix + 8, cy + 10, 16, PRIMARY)
    c.text_line(ix + 24, cy, 20, "Calibration (manual / visual)", 14,
                600, TEXT)
    cy += 20 + 12
    c.text_line(ix, cy, 18,
                "Per-channel correction and gamma for your own eyes "
                "on your own fans. This is manual visual "
                "calibration, not lab accuracy.", 12, 400, MUTED)
    cy += 18 + 12
    for i, label in enumerate(("Gamma", "Red correction",
                               "Green correction", "Blue correction")):
        sx = ix + (i % 2) * (col_w + 20)
        sy = cy + (i // 2) * 66
        range_control(c, sx, sy, col_w, label, 100)
    cy += 112 + 12
    c.text_line(ix, cy, 32, "White balance", 12, 400, MUTED)
    cx = ix + c.text_w("White balance", 12) + 8
    for name in ("Warm", "Neutral", "Cool"):
        cx += chip(c, cx, cy, name, active=(name == "Neutral"),
                   h=32) + 8
    return h


def studio_content(c, y):
    grad = (hexcol("#a020f0"), hexcol("#00e5ff"))
    y += led_preview_card(c, MAIN_X, y, MAIN_W, effect="Gradient",
                          gradient=grad) + GAP
    # one Studio card, gap-6 p-6
    ix, iw = MAIN_X + 24, MAIN_W - 48
    # measure
    ace_h = 32 + 25 + 20 + 200 + 20 + 32 + 20 + 260 + 20 + 218
    card_h = (48 + 33 + 24 + 44 + 24 + 72 + 24 + 180 + 24 + 50 + 24
              + 50 + 24 + ace_h + 24 + 48)
    c.card((MAIN_X, y, MAIN_R, y + card_h))
    cy = y + 24
    icon_tile(c, ix, cy - 3, 40, "wand", "primary", 22)
    c.text_line(ix + 52, cy - 3, 40, "Lighting Studio", 22, 700, TEXT)
    cy += 33 + 24
    # tabs: grid-cols-2 gap-1 rounded-lg border bg-secondary p-1
    c.rr((ix, cy, ix + iw, cy + 44), 8, fill=SECONDARY,
         outline=BORDER)
    tab_w = (iw - 8 - 4) / 2
    c.glow((ix + 4, cy + 4, ix + 4 + tab_w, cy + 40), 6, PRIMARY,
           alpha=80, blur=10)
    c.gradient((ix + 4, cy + 4, ix + 4 + tab_w, cy + 40),
               [(0, PRIMARY), (1, PRIMARY_STRONG)], radius=6)
    c.text_line(ix + 4 + tab_w / 2, cy + 4, 36, "Preset effect", 14,
                500, WHITE, align="center")
    c.text_line(ix + 8 + tab_w + tab_w / 2, cy + 4, 36,
                "Custom gradient", 14, 400, MUTED, align="center")
    cy += 44 + 24
    c.text_line(ix, cy, 20, "Effect", 14, 500, TEXT)
    effect_select(c, ix, cy + 28, iw, "Gradient",
                  [hexcol("#a020f0"), hexcol("#ff4fa3"),
                   hexcol("#00e5ff")])
    cy += 72 + 24
    # gradient stops editor
    c.text_line(ix, cy, 20, "Gradient stops", 14, 500, TEXT)
    c.text_line(ix + iw, cy, 20, "2 of 8 colours", 12, 400, MUTED,
                align="right")
    cy += 20 + 12
    c.gradient((ix, cy, ix + iw, cy + 16),
               [(0, grad[0]), (1, grad[1])], radius=8)
    c.rr((ix, cy, ix + iw, cy + 16), 8, outline=BORDER)
    cy += 16 + 12
    for stop, pos in (("#A020F0", "0%"), ("#00E5FF", "100%")):
        c.ellipse((ix, cy, ix + 36, cy + 36), fill=hexcol(stop),
                  outline=BORDER)
        c.text_line(ix + 48, cy, 36, stop, 14, 400, MUTED, mono=True)
        c.text_line(ix + iw - 44 - 12, cy, 36, pos, 13, 400, MUTED,
                    mono=True, align="right")
        c.rr((ix + iw - 36, cy, ix + iw, cy + 36), 9,
             fill=SECONDARY, outline=BORDER)
        icon(c, "x", ix + iw - 18, cy + 18, 16, ICON_INACTIVE)
        cy += 44
    cy += 4
    bw = 12 + 16 + 8 + c.text_w("Add stop", 14) + 12
    button(c, (ix, cy, ix + bw, cy + 36), "Add stop",
           icon_kind="plus")
    cx = ix + bw + 8
    for name, stops in PRESETS:
        cx += chip(c, cx, cy, name, mini_stops=stops) + 8
    cy += 36 + 24
    range_control(c, ix, cy, iw, "Brightness (software)", 100,
                  icon_kind="sun")
    cy += 50 + 24
    range_control(c, ix, cy, iw, "Speed", 50, icon_kind="gauge")
    cy += 50 + 24
    cy += colour_engine(c, ix, cy, iw) + 24
    button(c, (ix, cy, ix + iw, cy + 48), "Apply gradient effect",
           kind="primary", icon_kind="check", size=16, weight=500)
    return y + card_h


# ------------------------------------------------------- secondary pages
def sync_content(c, y):
    rows = [("Motherboard", "cpu", "active", "Synced", True, True),
            ("ARGB Headers", "cable", "active", "Synced", True, True),
            ("RAM", "ram", "unsupported", "DETECTED ONLY", False, False),
            ("Peripherals", "keyboard", "unsupported",
             "PENDING CAPTURE", False, False)]
    ix, iw = MAIN_X + 24, MAIN_W - 48
    row_h = 80
    card_h = 24 + 40 + 14 + len(rows) * row_h + 16
    c.card((MAIN_X, y, MAIN_R, y + card_h))
    c.text_line(ix, y + 24, 40, "Lighting devices", 22, 700, TEXT)
    bw = 208
    button(c, (ix + iw - bw, y + 24, ix + iw, y + 64),
           "Select all supported", icon_kind="refresh")
    ry = y + 24 + 40 + 14
    for i, (name, kind, status, label, sup, on) in enumerate(rows):
        if i:
            c.line([(ix + 64, ry), (ix + iw, ry)],
                   blend(BORDER, CARD, 0.55), 1)
        cy = ry + row_h / 2
        icon_tile(c, ix, cy - 24, 48, kind,
                  "primary" if sup else "muted", 26, stroke=1.5)
        c.text_line(ix + 64, cy - 24, 24, name, 16, 500, TEXT)
        status_dot(c, ix + 64 + 4.5, cy + 14, status)
        c.text_line(ix + 64 + 17, cy + 4, 20, label, 13, 400, MUTED)
        switch(c, ix + iw - 44, cy - 12, on, disabled=not sup)
        ry += row_h
    return y + card_h

def compat_detected(c, y):
    rows = [("ASUS TUF GAMING B850M-E WIFI", "Motherboard · ASUS",
             "VERIFIED", "success", "cpu"),
            ("ARGB Header 1", "ARGB header · 60 LEDs configured",
             "VERIFIED", "success", "fan"),
            ("ARGB Header 2", "ARGB header · 60 LEDs configured",
             "VERIFIED", "success", "fan"),
            ("G.Skill Trident Z5 Neo", "RAM · DETECTED ONLY",
             "DETECTED ONLY", "grey", "ram"),
            ("Bloody MS68", "Keyboard · PENDING CAPTURE",
             "PENDING CAPTURE", "grey", "keyboard"),
            ("Glorious Model O (wired)", "Mouse · PENDING CAPTURE",
             "PENDING CAPTURE", "grey", "mouse")]
    ix, iw = MAIN_X + 24, MAIN_W - 48
    row_h = 76
    card_h = 24 + 40 + 12 + len(rows) * row_h + 16
    c.card((MAIN_X, y, MAIN_R, y + card_h))
    c.text_line(ix, y + 24, 40, "Detected hardware", 22, 700, TEXT)
    ry = y + 24 + 40 + 12
    for i, (name, detail, label, kind, ik) in enumerate(rows):
        if i:
            c.line([(ix + 56, ry), (ix + iw, ry)],
                   blend(BORDER, CARD, 0.55), 1)
        cy = ry + row_h / 2
        icon_tile(c, ix, cy - 20, 40, ik,
                  "primary" if kind == "success" else "muted", 22,
                  stroke=1.5)
        c.text_line(ix + 56, cy - 24, 24, name, 16, 500, TEXT)
        c.text_line(ix + 56, cy + 2, 20, detail, 13, 400, MUTED)
        badge(c, ix + iw, cy, label, kind)
        ry += row_h
    return y + card_h

DRIVERS = [
    ("ASUS motherboard ARGB", "ASUS · Present · Active · Zone "
     "motherboard", "VERIFIED", "success", True, None, True),
    ("Experimental board driver", "Board family · Present · Active",
     "EXPERIMENTAL", "amber", True, None, False),
    ("Bloody MS68 driver", "Keyboard · Present · Not active",
     "PENDING CAPTURE", "grey", False,
     "Waiting for a hardware capture. No writes are sent.", False),
    ("Glorious Model O driver", "Mouse · Present · Not active",
     "PENDING CAPTURE", "grey", False,
     "Waiting for a hardware capture. No writes are sent.", False),
    ("RAM / GPU paths", "Not detected", "BLOCKED", "grey", False,
     "Detected only — control is blocked for safety.", False),
]


def driver_confirm_panel(c, x, y, w, driver_name,
                         measure_only=False):
    """Inline alertdialog: rounded-lg border amber-400/40
    bg-amber-400/5 p-4 gap-3. Amber lives here only."""
    ix, iw = x + 16, w - 32
    body = (f"EXPERIMENTAL driver. {driver_name} has not passed its "
            "physical test on this exact hardware yet. Applying is "
            "volatile only: nothing is saved to the device, and the "
            "change lasts only until it is reset or power-cycled.")
    body_h = len(c.wrap(body, 14, 400, iw)) * 23
    checks = ["I am present with this PC and can watch the lighting "
              "while it is applied.",
              "I understand this driver is EXPERIMENTAL, its "
              "physical test is still pending, and I opt in to "
              "trying it."]
    check_h = [len(c.wrap(t, 14, 400, iw - 28)) * 23 for t in checks]
    h = 16 + body_h + 12 + check_h[0] + 12 + check_h[1] + 12 + 40 + 16
    if measure_only:
        return h
    c.rr((x, y, x + w, y + h), 8,
         fill=blend(AMBER, CARD, 0.05),
         outline=blend(AMBER, CARD, 0.40))
    cy = y + 16
    # bold lead-in then wrapped body
    lead = "EXPERIMENTAL driver. "
    rest = body[len(lead):]
    lw = c.text_w(lead, 14, 500)
    first_w = iw - lw
    words = rest.split()
    first, rest_words = "", words
    while rest_words and c.text_w(
            (first + " " + rest_words[0]).strip(), 14) <= first_w:
        first = (first + " " + rest_words[0]).strip()
        rest_words = rest_words[1:]
    c.text_line(ix, cy, 23, lead, 14, 500, TEXT)
    c.text_line(ix + lw, cy, 23, first, 14, 400, TEXT)
    c.paragraph(ix, cy + 23, " ".join(rest_words), 14, 23, 400, TEXT,
                iw)
    cy += body_h + 12
    for text, hh in zip(checks, check_h):
        c.rr((ix, cy + 4, ix + 16, cy + 20), 3, fill=SECONDARY,
             outline=BORDER)
        c.paragraph(ix + 28, cy, text, 14, 23, 400, TEXT, iw - 28)
        cy += hh + 12
    bw = 16 + c.text_w("Confirm and apply", 14) + 16
    button(c, (ix, cy, ix + bw, cy + 40), "Confirm and apply",
           disabled=True)
    bw2 = 16 + c.text_w("Cancel", 14) + 16
    button(c, (ix + bw + 8, cy, ix + bw + 8 + bw2, cy + 40),
           "Cancel")
    return h


def compat_drivers(c, y, confirm=False):
    ix, iw = MAIN_X + 24, MAIN_W - 48
    desc = ("Drivers detected on this system, present first. "
            "EXPERIMENTAL drivers can be tried with your "
            "confirmation while their physical test is still "
            "pending; they are not VERIFIED yet.")
    desc_h = len(c.wrap(desc, 14, 400, iw)) * 23
    # measure rows
    def row_h(driver):
        h = 32 + 44
        if driver[5]:
            h += 12 + len(c.wrap(driver[5], 13, 400, iw)) * 21
        if confirm and driver[3] == "amber":
            h = 72 + driver_confirm_panel(
                c, ix, 0, iw, driver[0], measure_only=True) + 16
        return h
    card_h = (24 + 33 + 4 + desc_h + 16
              + sum(row_h(d) for d in DRIVERS) + 24)
    c.card((MAIN_X, y, MAIN_R, y + card_h))
    c.text_line(ix, y + 24, 33, "Lighting drivers", 22, 700, TEXT)
    c.paragraph(ix, y + 24 + 37, desc, 14, 23, 400, MUTED, iw)
    ry = y + 24 + 37 + desc_h + 16
    for i, (name, detail, label, kind, selectable, note,
            selected) in enumerate(DRIVERS):
        rh = row_h(DRIVERS[i])
        if i:
            c.line([(ix, ry), (ix + iw, ry)], BORDER, 1)
        a = 1.0 if selectable else 0.6
        if selected:
            c.rr((ix - 12, ry + 4, ix + iw + 12, ry + rh - 4), 8,
                 fill=blend(ACCENT, CARD, 0.4))
        c.text_line(ix, ry + 16, 24, name, 16, 500,
                    blend(TEXT, CARD, a))
        c.text_line(ix, ry + 40, 20, detail, 13, 400,
                    blend(MUTED, CARD, a))
        badge(c, ix + iw - 88 - 12, ry + 38, label, kind)
        button(c, (ix + iw - 88, ry + 18, ix + iw, ry + 58),
               "Apply", disabled=not selectable)
        cy = ry + 72
        if note:
            cy += c.paragraph(ix, cy, note, 13, 21, 400,
                              blend(MUTED, CARD, a), iw) + 0
            cy += 0
        if confirm and kind == "amber":
            driver_confirm_panel(c, ix, ry + 72, iw, name)
        ry += rh
    return y + card_h


def compat_catalogue(c, y):
    ix, iw = MAIN_X + 24, MAIN_W - 48
    h = 24 + 33 + 24
    c.card((MAIN_X, y, MAIN_R, y + h))
    c.text_line(ix, y + 24, 33,
                "Unsupported devices & board catalogue", 22, 700,
                TEXT)
    c.text_line(ix + iw - 48, y + 24, 33, "24", 13, 400, MUTED,
                align="right")
    c.ellipse((ix + iw - 36, y + 22, ix + iw, y + 58),
              fill=SECONDARY, outline=BORDER)
    icon(c, "chevron-down", ix + iw - 18, y + 40, 18,
         ICON_INACTIVE)
    return y + h


def compat_diagnostics(c, y):
    ix, iw = MAIN_X + 24, MAIN_W - 48
    desc = ("Ask the Neuro Engine for its live status, any "
            "vendor-app conflicts, and what it can actually "
            "control. Nothing runs in the background — this checks "
            "only when you click.")
    desc_h = len(c.wrap(desc, 14, 400, iw)) * 23
    h = 24 + 40 + 16 + desc_h + 24
    c.card((MAIN_X, y, MAIN_R, y + h))
    c.text_line(ix, y + 24, 40, "Diagnostics", 22, 700, TEXT)
    bw2 = 176
    button(c, (ix + iw - bw2, y + 24, ix + iw, y + 64),
           "Release ownership")
    bw1 = 176
    button(c, (ix + iw - bw2 - 8 - bw1, y + 24,
               ix + iw - bw2 - 8, y + 64), "Run diagnostics",
           icon_kind="refresh")
    c.paragraph(ix, y + 80, desc, 14, 23, 400, MUTED, iw)
    return y + h


def compat_content(c, y, confirm=False):
    y = compat_detected(c, y) + GAP
    y = compat_drivers(c, y, confirm=confirm) + GAP
    y = compat_catalogue(c, y) + GAP
    y = compat_diagnostics(c, y)
    return y


def settings_content(c, y):
    ix, iw = MAIN_X + 24, MAIN_W - 48
    # Same six rows/icons/order as Pages/SettingsPage.xaml.
    prefs = [("Launch at startup", "zap",
              "Start N/RGB minimised when Windows boots.", False),
             ("Minimise to tray", "layers",
              "Minimising the window hides N/RGB in the system tray.", False),
             ("Restore last effect", "history",
              "Re-apply your last lighting when N/RGB opens.", True),
             ("Low CPU mode", "gauge",
              "Step the preview animation at 15fps instead of "
              "smoothly at the display rate, to save power.", False),
             ("Lights off on sleep", "power",
              "Turn synced zones off when the PC sleeps, back on "
              "at wake.", False),
             ("Auto-profile switching", "bookmark",
              "Apply a saved profile when a matching app stays in front.", False)]
    row_h = 80
    card_h = 24 + 40 + 10 + len(prefs) * row_h + 16
    c.card((MAIN_X, y, MAIN_R, y + card_h))
    c.text_line(ix, y + 24, 40, "Preferences", 22, 700, TEXT)
    ry = y + 24 + 40 + 10
    for i, (label, ik, hint, on) in enumerate(prefs):
        if i:
            c.line([(ix + 56, ry), (ix + iw, ry)],
                   blend(BORDER, CARD, 0.55), 1)
        cy = ry + row_h / 2
        icon_tile(c, ix, cy - 20, 40, ik, "primary", 22)
        c.text_line(ix + 56, cy - 24, 24, label, 16, 500, TEXT)
        c.text_line(ix + 56, cy + 2, 20, hint, 13, 400, MUTED)
        switch(c, ix + iw - 44, cy - 12, on)
        ry += row_h
    y += card_h + GAP
    desc = ("Saves the current studio effect for the 1 selected "
            "channel. The automatic \u201clast\u201d profile is what Restore "
            "last effect re-applies.")
    desc_h = len(c.wrap(desc, 13, 400, iw)) * 21
    profiles = [("last", True), ("Purple Static", False)]
    prof_h = 68
    card_h = (24 + 40 + 16 + 44 + 14 + desc_h + 10
              + len(profiles) * prof_h + 16)
    c.card((MAIN_X, y, MAIN_R, y + card_h))
    c.text_line(ix, y + 24, 40, "Lighting profiles", 22, 700, TEXT)
    ry = y + 24 + 40 + 16
    bw_s, bw_r = 132, 120
    input_box(c, (ix, ry, ix + iw - bw_s - bw_r - 16, ry + 44),
              "Profile name", colour=MUTED, fill=SECONDARY)
    button(c, (ix + iw - bw_s - bw_r - 8, ry,
               ix + iw - bw_r - 8, ry + 44), "Save current")
    button(c, (ix + iw - bw_r, ry, ix + iw, ry + 44), "Refresh",
           icon_kind="refresh")
    ry += 44 + 14
    c.paragraph(ix, ry, desc, 13, 21, 400, MUTED, iw)
    ry += desc_h + 10
    for i, (name, auto) in enumerate(profiles):
        if i:
            c.line([(ix + 56, ry), (ix + iw, ry)],
                   blend(BORDER, CARD, 0.55), 1)
        cy = ry + prof_h / 2
        icon_tile(c, ix, cy - 20, 40, "bookmark", "primary", 22)
        w = c.text_line(ix + 56, cy - 12, 24, name, 16, 500, TEXT)
        if auto:
            c.text_line(ix + 56 + w + 8, cy - 10, 20, "automatic",
                        13, 400, MUTED)
        button(c, (ix + iw - 136, cy - 20, ix + iw, cy + 20),
               "Delete")
        button(c, (ix + iw - 136 - 8 - 96, cy - 20,
                   ix + iw - 136 - 8, cy + 20), "Apply")
        ry += prof_h
    y += card_h + GAP
    rows = [("Bloody MS68", "keyboard",
             "Keyboard · Waiting for a hardware capture. No writes."),
            ("Glorious Model O (wired)", "mouse",
             "Mouse · Waiting for a hardware capture. No writes.")]
    row_h = 80
    card_h = 24 + 40 + 10 + len(rows) * row_h + 16
    c.card((MAIN_X, y, MAIN_R, y + card_h))
    c.text_line(ix, y + 24, 40, "Mouse & Keyboard", 22, 700, TEXT)
    ry = y + 24 + 40 + 10
    for i, (name, kind, detail) in enumerate(rows):
        if i:
            c.line([(ix + 60, ry), (ix + iw, ry)],
                   blend(BORDER, CARD, 0.55), 1)
        cy = ry + row_h / 2
        icon_tile(c, ix, cy - 22, 44, kind, "muted", 24, stroke=1.5)
        c.text_line(ix + 60, cy - 24, 24, name, 16, 500, TEXT)
        c.text_line(ix + 60, cy + 2, 20, detail, 13, 400, MUTED)
        badge(c, ix + iw, cy, "PENDING CAPTURE", "grey")
        ry += row_h
    return y + card_h

def about_content(c, y):
    ix, iw = MAIN_X + 24, MAIN_W - 48
    para = ("N/RGB controls ASUS motherboard and ARGB header "
            "lighting from one quiet, fast control surface — ASUS "
            "motherboards only for now. Keyboard and mouse colour "
            "can apply over HID LampArray or the official vendor "
            "peripheral SDK where the device supports it; RAM "
            "stays detected-only. No vendor bloat, no background "
            "clutter.")
    para_w = 578                   # max-w-prose
    para_h = len(c.wrap(para, 16, 400, para_w)) * 26
    card_h = 24 + 48 + 16 + para_h + 16 + 3 * 28 - 8 + 16 + 40 + 24
    c.card((MAIN_X, y, MAIN_R, y + card_h))
    logo(c, ix, y + 24, 48)
    c.paragraph(ix, y + 24 + 48 + 16, para, 16, 26, 400, MUTED,
                para_w)
    dy = y + 24 + 48 + 16 + para_h + 16
    rows = [("Version", "0.1"), ("Support", "ASUS motherboards "
             "only"), ("Controller", "Detected")]
    label_w = max(c.text_w(r[0], 14, mono=True) for r in rows)
    for i, (label, value) in enumerate(rows):
        c.text_line(ix, dy + i * 28, 20, label, 14, 400, MUTED,
                    mono=True)
        c.text_line(ix + 160, dy + i * 28, 20, value, 14,
                    400, TEXT, mono=True)
    by = dy + 3 * 28 - 8 + 16
    button(c, (ix, by, ix + 184, by + 40), "Check for updates")
    y += card_h + GAP
    items = [
        ("Controller not detected",
         "N/RGB drives ASUS motherboard ARGB (5V, 3-pin) headers "
         "only. Check the strip is on a 5V ARGB header — not a "
         "12V RGB (4-pin) header — then use Retry detection on "
         "the dashboard banner."),
        ("Safe mode / vendor app conflict",
         "Another lighting app or vendor service can claim the "
         "controller first. Close it fully (including its "
         "background service), then run Diagnostics on the "
         "Compatibility page to see the conflict state the Neuro "
         "Engine reports."),
        ("Preview changed but lights did not",
         "The preview shows your draft. Selecting a zone applies "
         "the current settings to it right away; other changes "
         "reach the hardware when you press Apply and the Neuro "
         "Engine confirms the channels — the caption says Synced "
         "only then."),
        ("Lights reset after restart or sleep",
         "Turn on Restore last effect in Settings to re-apply "
         "your last confirmed lighting when N/RGB opens, and "
         "Lights off on sleep if you want synced zones dark "
         "while the PC sleeps."),
        ("RAM is read-only; keyboard/mouse colour",
         "RAM is detected-only and stays grey: there is no safe "
         "documented direct path. Keyboard and mouse colour "
         "applies over HID LampArray, or the official vendor "
         "peripheral SDK with the vendor peripheral utility "
         "running, only where the device confirms it."),
        ("Save a look you like",
         "Set the effect in Lighting Studio, select your "
         "devices, then save it under Lighting profiles in "
         "Settings. Applying a profile reports exactly which "
         "channels the Neuro Engine confirmed."),
    ]
    heights = [16 + 24 + 4 + len(c.wrap(b, 14, 400, iw)) * 23 + 16
               for _, b in items]
    card_h = 24 + 33 + 16 + sum(heights) + 24
    c.card((MAIN_X, y, MAIN_R, y + card_h))
    c.text_line(ix, y + 24, 33, "Help & troubleshooting", 22, 700,
                TEXT)
    ry = y + 24 + 33 + 16
    for i, ((title, body), rh) in enumerate(zip(items, heights)):
        if i:
            c.line([(ix, ry), (ix + iw, ry)], BORDER, 1)
        c.text_line(ix, ry + 16, 24, title, 16, 500, TEXT)
        c.paragraph(ix, ry + 44, body, 14, 23, 400, MUTED, iw)
        ry += rh
    return y + card_h


# ---------------------------------------------------------------- splash
SPECTRUM = [(255, 59, 48), (255, 138, 61), (255, 212, 59),
            (61, 220, 132), (45, 212, 191), (34, 211, 238),
            (47, 123, 255), (139, 92, 246), (217, 70, 239),
            (255, 46, 136)]


def spectrum_colour(t):
    wrapped = t % 1.0
    pos = wrapped * len(SPECTRUM)
    i = int(pos) % len(SPECTRUM)
    j = (i + 1) % len(SPECTRUM)
    f = pos - int(pos)
    s = f * f * (3 - 2 * f)
    return tuple(SPECTRUM[i][m] + (SPECTRUM[j][m] - SPECTRUM[i][m])
                 * s for m in range(3))


def splash(error=False):
    """1280x800 design. Radial aurora, gradient-N logo, tagline,
    one thin spectrum wave, LOADING tracking .55em (or error)."""
    c = Canvas(800, bg=(5, 7, 15))
    # radial gradients (ellipse 80% 60% at 50% 44%, then violet)
    for (cx, cy, rx, ry, stops, max_a) in [
            (640, 352, 560, 270,
             [(0, (21, 28, 66)), (0.52, BG), (1, (5, 7, 15))], 255),
            (640, 320, 380, 170,
             [(0, (109, 64, 246)), (1, (109, 64, 246))], 52)]:
        layer = Image.new("RGBA", c.img.size, (0, 0, 0, 0))
        ld = ImageDraw.Draw(layer)
        for i in range(64, 0, -1):
            t = i / 64
            for (p0, c0), (p1, c1) in zip(stops, stops[1:]):
                if p0 <= t <= p1:
                    f = (t - p0) / (p1 - p0)
                    col = tuple(round(c0[m] + (c1[m] - c0[m]) * f)
                                for m in range(3))
                    break
            else:
                col = stops[-1][1]
            a = max_a if max_a == 255 else round(max_a * (1 - t))
            ld.ellipse(c._box((cx - rx * t, cy - ry * t,
                               cx + rx * t, cy + ry * t)),
                       fill=(*col, a))
        layer = layer.filter(ImageFilter.GaussianBlur(14 * K))
        c.img.alpha_composite(layer)
        c.d = ImageDraw.Draw(c.img)
    # column: logo 96, gap 12, tagline, mt 32, wave 672x144,
    # mt 40, loading/error block; centred
    block_h = 96 + 12 + 16 + 32 + 144 + 40 + (28 + 10 + 20
                                               if not error else 20
                                               + 12 + 20 + 12 + 40)
    y = (800 - block_h) / 2
    # logo glow drop-shadow
    lw = c.text_w("N/RGB", 96, 900, tracking=-0.025, italic=True)
    c.glow((640 - lw / 2, y, 640 + lw / 2, y + 96), 24, PRIMARY,
           alpha=55, blur=26, grow=6)
    logo(c, 640 - lw / 2, y, 96, gradient_n=True)
    y += 96 + 12
    tag = "UNIFIED LIGHTING CONTROL"
    tw = c.text_w(tag, 11, 400, tracking=0.34)
    c.gradient((640 - tw / 2 - 44, y + 8, 640 - tw / 2 - 12, y + 9),
               [(0, (10, 15, 31)), (1, blend(PRIMARY, BG, 0.6))])
    c.gradient((640 + tw / 2 + 12, y + 8, 640 + tw / 2 + 44, y + 9),
               [(0, blend(PRIMARY, BG, 0.6)), (1, (10, 15, 31))])
    c.text_line(640, y, 16, tag, 11, 400, MUTED, tracking=0.34,
                align="center")
    y += 16 + 32
    # wave (drawWaveLine at t=2.4)
    wx, ww, wh = 640 - 336, 672, 144
    tsec = 2.4
    breathe = 0.82 + 0.18 * math.sin(tsec * 0.32)
    amp = wh * 0.38 * breathe
    pts = []
    for i in range(181):
        u = i / 180
        taper = math.sin(u * math.pi) ** 0.45
        yy = (wh / 2 + math.sin(u * math.pi * 2.1 - tsec * 0.85)
              * amp * taper
              + math.sin(u * math.pi * 4.3 - tsec * 1.3)
              * amp * 0.20 * taper
              + math.sin(u * math.pi * 7.0 - tsec * 1.8)
              * amp * 0.055 * taper)
        pts.append((wx + u * ww, y + yy, taper))
    travel = tsec * 0.026
    # halo pass on its own layer, blurred (shadowBlur)
    halo = Image.new("RGBA", c.img.size, (0, 0, 0, 0))
    hd = ImageDraw.Draw(halo)
    for i in range(180):
        u = (i + 0.5) / 180
        col = spectrum_colour(u * 0.85 - travel)
        edge = math.sin(u * math.pi) ** 1.4
        hd.line([(pts[i][0] * K, pts[i][1] * K),
                 (pts[i + 1][0] * K, pts[i + 1][1] * K)],
                fill=(*(round(v) for v in col),
                      round(255 * 0.34 * edge)),
                width=round(max(4, wh * 0.07) * K))
    halo = halo.filter(ImageFilter.GaussianBlur(wh * 0.22 * K / 3))
    c.img.alpha_composite(halo)
    c.d = ImageDraw.Draw(c.img)
    core_w = max(2.5, wh * 0.042)
    for i in range(180):
        u = (i + 0.5) / 180
        taper = (pts[i][2] + pts[i + 1][2]) / 2
        col = spectrum_colour(u * 0.85 - travel)
        lift = taper * taper * 0.35
        bright = tuple(round(col[m] + (255 - col[m]) * lift)
                       for m in range(3))
        alpha = taper ** 1.6
        bg = (10, 15, 31)
        c.line([pts[i][:2], pts[i + 1][:2]],
               blend(bright, bg, alpha),
               max(0.05, core_w * taper ** 0.8))
    y += wh + 40
    if error:
        c.text_line(640, y, 20, "N/RGB could not start", 14, 500,
                    TEXT, align="center")
        c.text_line(640, y + 32, 20,
                    "The Neuro Engine did not answer during "
                    "startup.", 13, 400, MUTED, align="center")
        bw = 20 + c.text_w("Retry", 14, 500) + 20
        button(c, (640 - bw / 2, y + 64, 640 + bw / 2, y + 104),
               "Retry", kind="primary", weight=500)
    else:
        c.text_line(640, y, 28, "LOADING", 18, 800, TEXT,
                    tracking=0.55, align="center")
        c.text_line(640, y + 38, 20, "Detecting hardware", 13, 400,
                    MUTED, align="center")
    mock_label(c)
    return c.finish()


# ----------------------------------------------------------------- pages
def page(active, title, subtitle, content_fn, banner=SAFE_BANNER,
         effect="Rainbow Wave", synced="1 of 1 synced",
         power_on=True, preview_gradient=None, extra_h=0):
    """Two-pass: measure content on a scratch canvas, then render
    at the honest height so the sidebar bottom cluster anchors to
    the real page bottom."""
    scratch = Canvas(2400)
    y0 = shell(scratch, active, title, subtitle, banner, effect,
               synced, power_on, preview_gradient)
    bottom = content_fn(scratch, y0)
    height = round(bottom + 32 + extra_h)
    c = Canvas(height)
    y0 = shell(c, active, title, subtitle, banner, effect, synced,
               power_on, preview_gradient)
    content_fn(c, y0)
    mock_label(c)
    return c.finish()


PAGES = [
    ("splash", "Splash", lambda: splash()),
    ("home", "Home", lambda: page(
        "Home", "Dashboard",
        "Overview of every connected lighting device.",
        lambda c, y: home_content(c, y))),
    ("sync-center", "SyncCenter", lambda: page(
        "Sync Center", "Sync Center",
        "Choose which devices follow the master effect.",
        sync_content)),
    ("lighting-studio", "LightingStudio", lambda: page(
        "Lighting Studio", "Lighting Studio",
        "Craft effects and push them to your rig.",
        studio_content, effect="Gradient",
        preview_gradient=(hexcol("#a020f0"), hexcol("#00e5ff")))),
    ("compatibility", "Compatibility", lambda: page(
        "Compatibility", "Compatibility",
        "Hardware support detected on this system.",
        lambda c, y: compat_content(c, y))),
    ("driver-confirm", "DriverConfirm", lambda: page(
        "Compatibility", "Compatibility",
        "Hardware support detected on this system.",
        lambda c, y: compat_content(c, y, confirm=True))),
    ("settings", "Settings", lambda: page(
        "Settings", "Settings",
        "Startup, power and performance preferences.",
        settings_content)),
    ("about", "About", lambda: page(
        "About", "About", "Version and build information.",
        about_content)),
    ("splash-error", "SplashError", lambda: splash(error=True)),
    ("home-disabled", "HomeDisabled", lambda: page(
        "Home", "Dashboard",
        "Overview of every connected lighting device.",
        lambda c, y: home_content(c, y, disabled=True),
        banner=("Controller not detected",
                "No supported ASUS motherboard controller was "
                "found. ASUS motherboards only for now.", True),
        synced="0 of 0 synced", power_on=False)),
]


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for slug, name, builder in PAGES:
        img = builder()
        assert img.width == round(DESIGN_W * FINAL), img.size
        dest = OUT / f"winui-{slug}.png"
        img.save(dest)
        print(f"wrote {dest} {img.size[0]}x{img.size[1]}")
        if YOUR_FILES.is_dir():
            copy = YOUR_FILES / f"NRGB-WinUI-{name}.png"
            img.save(copy)
            print(f"wrote {copy}")


if __name__ == "__main__":
    main()
