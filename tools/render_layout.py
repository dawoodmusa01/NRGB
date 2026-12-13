#!/usr/bin/env python3
"""N/RGB home dashboard layout render (Version 0.14.0).

Mirror render of the v0 dashboard design: big italic N/RGB logo with
tagline, 220px sidebar with purple wave layer + sync status box,
Dashboard header with Lighting enabled pill, live preview strip of
small glowing LEDs with reflections, 4 device cards, Lighting Studio
and Device Zones. This is a design render, not a screenshot.

Design tokens (from the design's :root):
  --bg #0A0F1F   --surface #111834   --line #2A2F5A
  --text #E7E9F4 --muted #8890B0     --accent #8B5CF6  --radius 14px

Content overrides for the real app state:
  - side-foot shows v0.14.0
  - small subtitle line: ASUS motherboards only for now
  - Motherboard (ASUS, supported) and ARGB Headers (3 x 5V) toggles on
  - RAM and Peripherals greyed out, detected only
"""
import colorsys
import math
import os

from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

VERSION = "0.14.0"
VERSION_LABEL = "Version 0.14.0"
W, H = 1280, 820
S = 3  # supersample factor, downscaled with LANCZOS at save time
OUT = os.path.expanduser("~/workspace/your_files/nrgb-layout")
OUT_FILE = "01-home-dashboard.png"
PHASE = 0  # LED hue offset for animation-frame renders

# Exact design tokens.
BG = (0x0A, 0x0F, 0x1F)
SURFACE = (0x11, 0x18, 0x34)
LINE = (0x2A, 0x2F, 0x5A)
TEXT = (0xE7, 0xE9, 0xF4)
MUTED = (0x88, 0x90, 0xB0)
ACCENT = (0x8B, 0x5C, 0xF6)
GREEN = (0x34, 0xD3, 0x99)
RADIUS = 14

FONT_DIR = "/usr/share/fonts/truetype/noto/"


def font(size, weight="Regular", mono=False, italic=False):
    name = ("NotoSansMono-" if mono else "NotoSans-") + weight
    if italic:
        name += "Italic"
    name += ".ttf"
    return ImageFont.truetype(FONT_DIR + name, int(size * S))


def blend(color, base, alpha):
    """CSS opacity: result = alpha*color + (1-alpha)*base."""
    return tuple(round(alpha * c + (1 - alpha) * b) for c, b in zip(color, base))


class Canvas:
    def __init__(self):
        self.img = Image.new("RGB", (W * S, H * S), BG)
        self.d = ImageDraw.Draw(self.img, "RGBA")

    def rr(self, box, r, **kw):
        self.d.rounded_rectangle([v * S for v in box], radius=r * S, **kw)

    def rect(self, box, **kw):
        self.d.rectangle([v * S for v in box], **kw)

    def ellipse(self, box, **kw):
        self.d.ellipse([v * S for v in box], **kw)

    def line(self, pts, fill, w=1.8):
        # Round caps/joins like the design's SVG strokes.
        xy = [(x * S, y * S) for x, y in pts]
        self.d.line(xy, fill=fill, width=max(1, round(w * S)), joint="curve")
        r = w * S / 2
        for x, y in (xy[0], xy[-1]):
            self.d.ellipse([x - r, y - r, x + r, y + r], fill=fill)

    def arc(self, box, start, end, fill, w=1.8):
        self.d.arc([v * S for v in box], start, end, fill=fill,
                   width=max(1, round(w * S)))

    def text(self, xy, s, f, fill=TEXT, anchor="la"):
        self.d.text((xy[0] * S, xy[1] * S), s, font=f, fill=fill, anchor=anchor)

    def tw(self, s, f):
        return self.d.textlength(s, font=f) / S

    def save(self, name=None):
        os.makedirs(OUT, exist_ok=True)
        path = os.path.join(OUT, name or OUT_FILE)
        self.img.resize((W, H), Image.LANCZOS).save(path)
        print(path, W, H)


# ---------------------------------------------------------------- icons
# Stroke icons on the design's 24x24 grid, stroke-width 1.8, centred at
# (cx, cy) with the given pixel size. u = one grid unit.
def icon_home(c, cx, cy, size, color):
    u = size / 24
    c.line([(cx - 9 * u, cy - 1 * u), (cx, cy - 8 * u), (cx + 9 * u, cy - 1 * u)],
           color, 1.8 * u)
    c.line([(cx + 9 * u, cy - 1 * u), (cx + 9 * u, cy + 8 * u),
            (cx + 8 * u, cy + 9 * u), (cx + 3 * u, cy + 9 * u),
            (cx + 3 * u, cy + 3 * u), (cx - 3 * u, cy + 3 * u),
            (cx - 3 * u, cy + 9 * u), (cx - 8 * u, cy + 9 * u),
            (cx - 9 * u, cy + 8 * u), (cx - 9 * u, cy - 1 * u)], color, 1.8 * u)


def icon_sync(c, cx, cy, size, color):
    u = size / 24
    # Two arcs (r=8) with arrow heads, per the design paths.
    c.arc([cx - 8 * u, cy - 8 * u, cx + 8 * u, cy + 8 * u], 200, 335, color, 1.8 * u)
    c.arc([cx - 8 * u, cy - 8 * u, cx + 8 * u, cy + 8 * u], 20, 155, color, 1.8 * u)
    c.line([(cx + 8 * u, cy - 8 * u), (cx + 8 * u, cy - 3 * u),
            (cx + 3 * u, cy - 3 * u)], color, 1.8 * u)
    c.line([(cx - 8 * u, cy + 8 * u), (cx - 8 * u, cy + 3 * u),
            (cx - 3 * u, cy + 3 * u)], color, 1.8 * u)


def icon_bulb(c, cx, cy, size, color):
    u = size / 24
    # Bulb outline: arc over the top, narrowing to the screw base.
    pts = []
    for deg in range(140, 401, 10):
        a = math.radians(deg)
        pts.append((cx + 6 * u * math.cos(a), cy - 3 * u + 6 * u * math.sin(a)))
    c.line(pts, color, 1.8 * u)
    c.line([(cx - 3.5 * u, cy + 2.5 * u), (cx - 3 * u, cy + 6 * u),
            (cx + 3 * u, cy + 6 * u), (cx + 3.5 * u, cy + 2.5 * u)], color, 1.8 * u)
    c.line([(cx - 2 * u, cy + 9 * u), (cx + 2 * u, cy + 9 * u)], color, 1.8 * u)


def icon_shield(c, cx, cy, size, color):
    u = size / 24
    pts = [(cx, cy - 9 * u), (cx + 8 * u, cy - 5 * u), (cx + 8 * u, cy)]
    for deg in range(0, 91, 15):  # curve down to the bottom point
        a = math.radians(deg)
        pts.append((cx + 8 * u * math.cos(a), cy + 9 * u * math.sin(a) ** 1.4))
    for deg in range(90, -1, -15):
        a = math.radians(deg)
        pts.append((cx - 8 * u * math.cos(a), cy + 9 * u * math.sin(a) ** 1.4))
    pts += [(cx - 8 * u, cy), (cx - 8 * u, cy - 5 * u), (cx, cy - 9 * u)]
    c.line(pts, color, 1.8 * u)
    c.line([(cx - 3 * u, cy), (cx - 1 * u, cy + 2 * u), (cx + 4 * u, cy - 3 * u)],
           color, 1.8 * u)


def icon_gear(c, cx, cy, size, color):
    u = size / 24
    c.ellipse([cx - 3 * u, cy - 3 * u, cx + 3 * u, cy + 3 * u],
              outline=color, width=max(1, round(1.8 * u * S)))
    c.arc([cx - 6.2 * u, cy - 6.2 * u, cx + 6.2 * u, cy + 6.2 * u],
          0, 360, color, 1.8 * u)
    for i in range(8):  # spokes of the cog
        a = math.radians(i * 45)
        c.line([(cx + 5.6 * u * math.cos(a), cy + 5.6 * u * math.sin(a)),
                (cx + 8.6 * u * math.cos(a), cy + 8.6 * u * math.sin(a))],
               color, 2.4 * u)


def icon_info(c, cx, cy, size, color):
    u = size / 24
    c.ellipse([cx - 9 * u, cy - 9 * u, cx + 9 * u, cy + 9 * u],
              outline=color, width=max(1, round(1.8 * u * S)))
    c.line([(cx, cy - 1 * u), (cx, cy + 4 * u)], color, 1.8 * u)
    c.ellipse([cx - 1.1 * u, cy - 5.1 * u, cx + 1.1 * u, cy - 2.9 * u], fill=color)


def icon_chip(c, cx, cy, size, color):
    u = size / 24
    c.rr([cx - 8 * u, cy - 8 * u, cx + 8 * u, cy + 8 * u], 2 * u,
         outline=color, width=max(1, round(1.8 * u * S)))
    c.rr([cx - 4 * u, cy - 4 * u, cx + 4 * u, cy + 4 * u], 1 * u,
         outline=color, width=max(1, round(1.8 * u * S)))
    for o in (-3, 3):
        c.line([(cx - 10 * u, cy + o * u), (cx - 8 * u, cy + o * u)], color, 1.8 * u)
        c.line([(cx + 8 * u, cy + o * u), (cx + 10 * u, cy + o * u)], color, 1.8 * u)
        c.line([(cx + o * u, cy - 10 * u), (cx + o * u, cy - 8 * u)], color, 1.8 * u)
        c.line([(cx + o * u, cy + 8 * u), (cx + o * u, cy + 10 * u)], color, 1.8 * u)


def icon_argb(c, cx, cy, size, color):
    u = size / 24
    for o in (-5, 0, 5):
        c.line([(cx - 7 * u, cy + o * u), (cx + 7 * u, cy + o * u)], color, 1.8 * u)
        c.ellipse([cx - 8 * u, cy + (o - 1) * u, cx - 6 * u, cy + (o + 1) * u],
                  outline=color, width=max(1, round(1.8 * u * S)))


def icon_ram(c, cx, cy, size, color):
    u = size / 24
    c.rr([cx - 9 * u, cy - 5 * u, cx + 9 * u, cy + 5 * u], 1 * u,
         outline=color, width=max(1, round(1.8 * u * S)))
    for o in (-5, -1, 3):
        c.line([(cx + o * u, cy + 5 * u), (cx + o * u, cy + 8 * u)], color, 1.8 * u)
        c.line([(cx + o * u, cy - 2 * u), (cx + o * u, cy + 2 * u)], color, 1.8 * u)


def icon_keyboard(c, cx, cy, size, color):
    u = size / 24
    c.rr([cx - 10 * u, cy - 6 * u, cx + 10 * u, cy + 6 * u], 2 * u,
         outline=color, width=max(1, round(1.8 * u * S)))
    for o in (-6, -2, 2, 6):
        c.ellipse([cx + (o - 0.9) * u, cy - 2.9 * u,
                   cx + (o + 0.9) * u, cy - 1.1 * u], fill=color)
    c.line([(cx - 5 * u, cy + 2 * u), (cx + 5 * u, cy + 2 * u)], color, 1.8 * u)


def icon_wand(c, cx, cy, size, color):
    u = size / 24
    c.line([(cx - 7 * u, cy + 7 * u), (cx + 5 * u, cy - 5 * u)], color, 2.2 * u)
    for dx, dy in ((8, -8), (10, -3), (3, -10)):
        c.line([(cx + (dx - 2) * u, cy + dy * u),
                (cx + (dx + 2) * u, cy + dy * u)], color, 1.6 * u)
        c.line([(cx + dx * u, cy + (dy - 2) * u),
                (cx + dx * u, cy + (dy + 2) * u)], color, 1.6 * u)


def icon_layers(c, cx, cy, size, color):
    u = size / 24
    for dy in (-5, 0, 5):
        c.line([(cx - 9 * u, cy + dy * u), (cx, cy + (dy - 4) * u),
                (cx + 9 * u, cy + dy * u), (cx, cy + (dy + 4) * u),
                (cx - 9 * u, cy + dy * u)], color, 1.8 * u)


def icon_sun(c, cx, cy, size, color):
    u = size / 24
    c.ellipse([cx - 4 * u, cy - 4 * u, cx + 4 * u, cy + 4 * u],
              outline=color, width=max(1, round(1.8 * u * S)))
    for i in range(8):
        a = math.radians(i * 45)
        c.line([(cx + 6.5 * u * math.cos(a), cy + 6.5 * u * math.sin(a)),
                (cx + 9 * u * math.cos(a), cy + 9 * u * math.sin(a))],
               color, 1.8 * u)


def icon_gauge(c, cx, cy, size, color):
    u = size / 24
    c.arc([cx - 9 * u, cy - 9 * u, cx + 9 * u, cy + 9 * u], 180, 360,
          color, 1.8 * u)
    c.line([(cx, cy), (cx + 6 * u, cy - 6 * u)], color, 1.8 * u)
    c.ellipse([cx - 1.5 * u, cy - 1.5 * u, cx + 1.5 * u, cy + 1.5 * u],
              fill=color)


def icon_pulse(c, cx, cy, size, color):
    u = size / 24
    c.line([(cx - 10 * u, cy), (cx - 4 * u, cy), (cx - 1 * u, cy - 7 * u),
            (cx + 3 * u, cy + 7 * u), (cx + 6 * u, cy), (cx + 10 * u, cy)],
           color, 1.8 * u)


def icon_fan(c, cx, cy, size, color):
    u = size / 24
    c.ellipse([cx - 2 * u, cy - 2 * u, cx + 2 * u, cy + 2 * u],
              outline=color, width=max(1, round(1.6 * u * S)))
    for i in range(4):
        a = math.radians(i * 90 + 30)
        c.line([(cx + 2 * u * math.cos(a), cy + 2 * u * math.sin(a)),
                (cx + 8 * u * math.cos(a + 0.7),
                 cy + 8 * u * math.sin(a + 0.7))], color, 1.8 * u)


def gradient_rr(c, box, r, left, right):
    """Horizontal gradient clipped to a rounded rectangle."""
    x0, y0, x1, y1 = [int(v * S) for v in box]
    w, h = x1 - x0, y1 - y0
    grad = Image.new("RGB", (w, h))
    gd = ImageDraw.Draw(grad)
    for x in range(w):
        gd.line([(x, 0), (x, h)], fill=blend(right, left, x / max(1, w - 1)))
    mask = Image.new("L", (w, h), 0)
    ImageDraw.Draw(mask).rounded_rectangle([0, 0, w, h], radius=r * S,
                                           fill=255)
    c.img.paste(grad, (x0, y0), mask)
    c.d = ImageDraw.Draw(c.img, "RGBA")


def wave_layer(c, box):
    """Purple sine-wave ribbons with glow (sidebar bottom layer)."""
    x0, y0, x1, y1 = box
    c.rr(box, 12, fill=(0x0D, 0x0A, 0x24), outline=LINE, width=S)
    layer = Image.new("RGB", (W * S, H * S), (0, 0, 0))
    ld = ImageDraw.Draw(layer)
    mid = (y0 + y1) / 2
    for k in range(14):
        off = (k - 7) * 1.6
        amp = 24 + 7 * math.sin(k * 0.7)
        pts = []
        for i in range(61):
            x = x0 + (x1 - x0) * i / 60
            y = mid + off + amp * math.sin(i / 60 * math.pi * 2.2 + k * 0.35)
            pts.append((x * S, y * S))
        t = k / 13
        col = tuple(round(v * (0.45 + 0.85 * math.sin(t * math.pi)))
                    for v in (0xA8, 0x55, 0xF7))
        ld.line(pts, fill=col, width=max(1, round(1.3 * S)), joint="curve")
    layer = layer.filter(ImageFilter.GaussianBlur(1.4 * S))
    # Clip the glow to the rounded box, then lighten it over the card.
    mask = Image.new("L", (W * S, H * S), 0)
    ImageDraw.Draw(mask).rounded_rectangle(
        [v * S for v in box], radius=12 * S, fill=255)
    glow = ImageChops.lighter(c.img, layer)
    c.img = Image.composite(glow, c.img, mask)
    c.d = ImageDraw.Draw(c.img, "RGBA")
    c.rr(box, 12, outline=LINE, width=S)


# ------------------------------------------------------------- elements
def dot(c, cx, cy, on=True, dim=1.0):
    """7px status dot; green with a soft halo when on, muted when off."""
    if on:
        c.ellipse([cx - 6.5, cy - 6.5, cx + 6.5, cy + 6.5],
                  fill=blend(GREEN, BG, 0.15 * dim))
        c.ellipse([cx - 3.5, cy - 3.5, cx + 3.5, cy + 3.5],
                  fill=blend(GREEN, BG, dim))
    else:
        c.ellipse([cx - 3.5, cy - 3.5, cx + 3.5, cy + 3.5],
                  fill=blend(MUTED, BG, dim))


def toggle(c, x, y, on, dim=1.0):
    """38x22 toggle; accent track + knob right when on, line track when off."""
    track = ACCENT if on else LINE
    c.rr([x, y, x + 38, y + 22], 11, fill=blend(track, BG, dim))
    kx = x + 19 if on else x + 3  # knob 16px, 3px inset, 16px travel
    c.ellipse([kx, y + 3, kx + 16, y + 19], fill=blend(TEXT, BG, dim))


def sidebar(c, active=0):
    # aside: width 220, padding 24px 14px, border-right 1px line.
    c.rect([219, 0, 220, H], fill=LINE)

    # Brand: big italic N/RGB (N purple gradient, /RGB white) + tagline.
    bf = font(30, "ExtraBold", italic=True)
    x = 24
    # N with a vertical purple gradient, drawn on its own layer.
    nw = c.tw("N", bf)
    tile_w, tile_h = int((nw + 8) * S), 44 * S
    grad = Image.new("RGB", (tile_w, tile_h))
    gd = ImageDraw.Draw(grad)
    for i in range(tile_h):
        t = i / max(1, tile_h - 1)
        gd.line([(0, i), (tile_w, i)],
                fill=blend((0xD8, 0xB4, 0xFE), (0x8B, 0x5C, 0xF6), t))
    text_mask = Image.new("L", (tile_w, tile_h), 0)
    ImageDraw.Draw(text_mask).text((0, 0), "N", font=bf, fill=255)
    c.img.paste(grad, (int(x * S), 18 * S), text_mask)
    c.d = ImageDraw.Draw(c.img, "RGBA")
    x += nw
    c.text((x, 18), "/", bf, fill=MUTED)
    x += c.tw("/", bf)
    c.text((x, 18), "RGB", bf, fill=TEXT)
    c.text((25, 58), "Unified lighting control", font(11), fill=MUTED)

    # Nav: 44px items, 4px gap, purple gradient on the selected one.
    nav = [("Home", icon_home), ("Sync Center", icon_sync),
           ("Lighting Studio", icon_bulb),
           ("Compatibility", icon_shield),
           ("Settings", icon_gear), ("About", icon_info)]
    nav = [(label, icon, i == active) for i, (label, icon) in enumerate(nav)]
    y = 96
    for label, icon, active in nav:
        if active:
            gradient_rr(c, [14, y, 206, y + 44], 10,
                        (0x7C, 0x3A, 0xED), (0xA8, 0x55, 0xF7))
        icon(c, 14 + 12 + 9, y + 22, 18, TEXT if active else MUTED)
        c.text((14 + 12 + 18 + 12, y + 22), label,
               font(14, "SemiBold" if active else "Regular"),
               fill=TEXT if active else MUTED, anchor="lm")
        y += 48

    # Bottom layer: purple wave graphic, then the sync status box.
    # Honest counts: 2 supported groups, both selected in this render;
    # RAM/peripherals are detected only and never counted as synced.
    wave_layer(c, [14, H - 248, 206, H - 152])
    fy = H - 140
    c.rr([14, fy, 206, fy + 116], 12, fill=BG, outline=LINE, width=S)
    c.text((26, fy + 16), "Sync status", font(11), fill=MUTED)
    c.text((26, fy + 38), "2 of 2 supported selected",
           font(13, "SemiBold"), fill=TEXT)
    c.text((26, fy + 62), "RAM + peripherals: detected only",
           font(10), fill=MUTED)
    c.text((26, fy + 84), "v" + VERSION + " \u00b7 test build",
           font(11, mono=True), fill=MUTED)


def header(c, x, y, width):
    """Dashboard title + subtitle + Lighting enabled pill. Returns height."""
    c.rr([x, y, x + 5, y + 52], 2, fill=ACCENT)
    c.text((x + 18, y), "Dashboard", font(30, "Bold"), anchor="la")
    c.text((x + 18, y + 40), "Overview of every connected lighting device.",
           font(14), fill=MUTED, anchor="la")
    # Small ASUS-only note kept for honesty.
    c.text((x + 18, y + 62),
           "ASUS motherboards only for now - other motherboards coming soon",
           font(11), fill=blend(MUTED, BG, 0.8), anchor="la")
    height = 74

    # Master pill, bottom-aligned with the header block (align-items: flex-end).
    label = "Lighting enabled"
    lf = font(14)
    pill_w = 14 + 18 + c.tw(label, lf) + 12 + 38 + 14
    px = x + width - pill_w
    py = y + height - 38
    c.rr([px, py, px + pill_w, py + 38], 19, fill=SURFACE,
         outline=LINE, width=S)
    dot(c, px + 20, py + 19)
    c.text((px + 32, py + 19), label, lf, anchor="lm")
    toggle(c, px + pill_w - 14 - 38, py + 8, on=True)
    return height


def strip_card(c, x, y, width):
    """Live preview card: pulse label, effect name, small glowing LEDs."""
    height = 24 + 18 + 18 + 20 + 14 + 24
    c.rr([x, y, x + width, y + height], RADIUS, fill=SURFACE,
         outline=LINE, width=S)
    icon_pulse(c, x + 30, y + 33, 16, ACCENT)
    c.text((x + 44, y + 33), "L I V E   L I G H T I N G   P R E V I E W",
           font(11, "SemiBold"), fill=MUTED, anchor="lm")
    c.text((x + width - 24, y + 33), "Rainbow Wave",
           font(12, mono=True), fill=MUTED, anchor="rm")

    # 36 small rounded squares with glow and a soft reflection below.
    sx, sy = x + 24, y + 60
    led = 18
    step = (width - 48 - led) / 35
    colors = []
    for i in range(36):
        r, g, b = colorsys.hls_to_rgb(((i * 10 + 110 + PHASE) % 360) / 360, 0.58, 0.85)
        colors.append(tuple(round(v * 255) for v in (r, g, b)))
    glow = Image.new("RGB", (W * S, H * S), (0, 0, 0))
    gd = ImageDraw.Draw(glow)
    for i, col in enumerate(colors):
        lx = sx + i * step
        gd.rounded_rectangle(
            [(lx - 3) * S, (sy - 3) * S, (lx + led + 3) * S,
             (sy + led + 3) * S],
            radius=6 * S, fill=tuple(round(v * 0.5) for v in col))
        # reflection: same colour, faded, just under the LED
        gd.rounded_rectangle(
            [lx * S, (sy + led + 5) * S, (lx + led) * S,
             (sy + led + 13) * S],
            radius=4 * S, fill=tuple(round(v * 0.28) for v in col))
    glow = glow.filter(ImageFilter.GaussianBlur(3.5 * S))
    c.img = ImageChops.lighter(c.img, glow)
    c.d = ImageDraw.Draw(c.img, "RGBA")
    for i, col in enumerate(colors):
        lx = sx + i * step
        c.rr([lx, sy, lx + led, sy + led], 5, fill=col)
    return height


def device_card(c, x, y, width, icon, name, meta, status, detail,
                on, disabled):
    """One device card; disabled cards render greyed (detected only)."""
    dim = 0.55 if disabled else 1.0

    def col(base):
        return blend(base, BG, dim)

    height = 148
    c.rr([x, y, x + width, y + height], RADIUS, fill=col(SURFACE),
         outline=col(LINE), width=S)
    if not disabled:  # purple accent bar on the left edge (v0 design)
        gradient_rr(c, [x, y + 14, x + 4, y + height - 14], 2,
                    ACCENT, (0xC0, 0x84, 0xFC))
    # Plain purple line icon top-left (no box), toggle top-right.
    icon(c, x + 32, y + 34, 26, col(ACCENT if not disabled else MUTED))
    toggle(c, x + width - 18 - 38, y + 22, on=on, dim=dim)
    c.text((x + 18, y + 62), name, font(15, "SemiBold"),
           fill=col(TEXT), anchor="la")
    c.text((x + 18, y + 86), meta, font(12),
           fill=col(MUTED), anchor="la")
    # Status row: dot + honest word, detail, chevron.
    sy = y + height - 28
    dot(c, x + 18 + 3.5, sy, on=on and not disabled, dim=dim)
    c.text((x + 18 + 14, sy), status, font(12),
           fill=col(MUTED), anchor="lm")
    c.text((x + width - 36, sy), detail, font(11, mono=True),
           fill=col(MUTED), anchor="rm")
    c.line([(x + width - 24, sy - 5), (x + width - 18, sy),
            (x + width - 24, sy + 5)], col(MUTED), 1.8)
    return height


def lower_panels(c, x, y, width):
    """Lighting Studio + Device Zones, exactly as the v0 design."""
    gap = 16
    lw = (width - gap) * 6 / 11
    rw = width - gap - lw
    height = 336
    # Left: Lighting Studio
    c.rr([x, y, x + lw, y + height], RADIUS, fill=SURFACE,
         outline=LINE, width=S)
    icon_wand(c, x + 32, y + 32, 18, ACCENT)
    c.text((x + 48, y + 32), "Lighting Studio", font(17, "SemiBold"),
           anchor="lm")
    c.text((x + 20, y + 62), "Effect", font(13, "Medium"))
    ex = x + 20
    c.rr([ex, y + 82, x + lw - 20, y + 124], 10, fill=BG,
         outline=LINE, width=S)
    for i in range(6):  # rainbow dot in the dropdown
        a = math.radians(i * 60)
        r_, g_, b_ = colorsys.hls_to_rgb(i / 6, 0.58, 0.85)
        c.ellipse([ex + 22 + 6 * math.cos(a) - 5, y + 103 + 6 * math.sin(a) - 5,
                   ex + 22 + 6 * math.cos(a) + 5, y + 103 + 6 * math.sin(a) + 5],
                  fill=tuple(round(v * 255) for v in (r_, g_, b_)))
    c.text((ex + 44, y + 103), "Rainbow Wave", font(14), anchor="lm")
    c.line([(x + lw - 42, y + 99), (x + lw - 36, y + 105),
            (x + lw - 30, y + 99)], MUTED, 1.8)
    c.text((x + 20, y + 142), "Colour", font(13, "Medium"))
    c.text((x + lw - 20, y + 142), "Used by Static and Breathing",
           font(11), fill=MUTED, anchor="ra")
    colors = [(0xEF,0x44,0x44),(0xF9,0x73,0x16),(0xFA,0xCC,0x15),
              (0x22,0xC5,0x5E),(0x22,0xD3,0xEE),(0x3B,0x82,0xF6),
              (0x8B,0x5C,0xF6)]
    for i, colr in enumerate(colors):
        cx = x + 34 + i * 42
        if i == 6:  # selected: white ring
            c.ellipse([cx - 17, y + 159, cx + 17, y + 193],
                      outline=TEXT, width=2 * S)
        c.ellipse([cx - 14, y + 162, cx + 14, y + 190], fill=colr)
    for icon, label, pct, yy in ((icon_sun, "Brightness", 80, y + 210),
                                 (icon_gauge, "Speed", 55, y + 250)):
        icon(c, x + 28, yy, 16, ACCENT)
        c.text((x + 42, yy), label, font(13), anchor="lm")
        c.text((x + lw - 20, yy), f"{pct}%", font(12, mono=True),
               fill=MUTED, anchor="rm")
        sx, sw = x + 20, lw - 40
        sy = yy + 16
        c.rr([sx, sy - 3, sx + sw, sy + 3], 3, fill=LINE)
        gradient_rr(c, [sx, sy - 3, sx + sw * pct / 100, sy + 3], 3,
                    (0x7C, 0x3A, 0xED), (0xA8, 0x55, 0xF7))
        kx = sx + sw * pct / 100
        c.ellipse([kx - 8, sy - 8, kx + 8, sy + 8], fill=TEXT,
                  outline=ACCENT, width=S)
    gradient_rr(c, [x + 20, y + height - 58, x + lw - 20, y + height - 14],
                10, (0x7C, 0x3A, 0xED), (0xA8, 0x55, 0xF7))
    c.text((x + lw / 2, y + height - 36), "Apply changes",
           font(15, "SemiBold"), anchor="mm")
    # Right: Device Zones, honest rows, RAM grey.
    rx = x + lw + gap
    c.rr([rx, y, rx + rw, y + height], RADIUS, fill=SURFACE,
         outline=LINE, width=S)
    icon_layers(c, rx + 32, y + 32, 18, ACCENT)
    c.text((rx + 48, y + 32), "Device Zones", font(17, "SemiBold"),
           anchor="lm")
    zones = [(icon_fan, "Motherboard", "Zone 1 \u00b7 onboard RGB",
              "Supported", False),
             (icon_argb, "ARGB Headers", "Zone 2 \u00b7 3 headers",
              "Supported", False),
             (icon_ram, "RAM", "Zone 3 \u00b7 detected only",
              "Detected only", True)]
    for i, (icon, name, sub, status, grey) in enumerate(zones):
        zy = y + 66 + i * 92
        dim = 0.55 if grey else 1.0
        def col(base, dim=dim):
            return blend(base, BG, dim)
        if i:
            c.rect([rx + 20, zy - 12, rx + rw - 20, zy - 11],
                   fill=blend(LINE, BG, 0.5))
        c.rr([rx + 20, zy + 8, rx + 56, zy + 44], 10,
             fill=col(blend(ACCENT, SURFACE, 0.18)))
        icon(c, rx + 38, zy + 26, 20, col(ACCENT if not grey else MUTED))
        c.text((rx + 68, zy + 8), name, font(14, "SemiBold"),
               fill=col(TEXT))
        c.text((rx + 68, zy + 30), sub, font(11), fill=col(MUTED))
        dot(c, rx + rw - 150, zy + 26, on=not grey, dim=dim)
        c.text((rx + rw - 138, zy + 26), status, font(12),
               fill=col(GREEN if not grey else MUTED), anchor="lm")
        c.line([(rx + rw - 30, zy + 21), (rx + rw - 24, zy + 26),
                (rx + rw - 30, zy + 31)], col(MUTED), 1.8)
    return height


def render():
    c = Canvas()
    sidebar(c)

    # main: padding 28px 32px, column gap 24px.
    x, y, width = 220 + 32, 28, W - 220 - 64
    y += header(c, x, y, width) + 24
    y += strip_card(c, x, y, width) + 24

    # Device grid: 4 columns, 16px gap.
    cards = [
        (icon_chip, "Motherboard", "ASUS Aura controller", "Supported",
         "", True, False),
        (icon_argb, "ARGB Headers", "3 headers \u00b7 5V 3-pin",
         "Supported", "", True, False),
        (icon_ram, "RAM", "Detected only - control pending",
         "Detected only", "", False, True),
        (icon_keyboard, "Peripherals", "Keyboard and mouse",
         "Not supported", "", False, True),
    ]
    card_w = (width - 3 * 16) / 4
    card_h = 0
    for i, (icon, name, meta, status, detail, on, disabled) in enumerate(cards):
        card_h = device_card(c, x + i * (card_w + 16), y, card_w,
                    icon, name, meta, status, detail, on, disabled)
    lower_panels(c, x, y + card_h + 24, width)
    c.save()



# ---------------------------------------------------------- other pages
def page_header(c, title, sub):
    x = 220 + 32
    c.text((x, 28), title, font(24, "SemiBold"))
    c.text((x, 62), sub, font(14), fill=MUTED)
    return x, 104, W - 220 - 64


def list_panel(c, x, y, width, height=520):
    c.rr([x, y, x + width, y + height], RADIUS, fill=SURFACE,
         outline=LINE, width=S)


def list_row(c, x, y, width, left, tag, ok=False, grey=False, dot_on=None):
    if dot_on is not None:
        dot(c, x + 32, y + 20, on=dot_on, dim=0.55 if grey else 1.0)
        tx = x + 48
    else:
        tx = x + 28
    c.text((tx, y + 20), left, font(14),
           fill=blend(MUTED, BG, 0.3) if grey else TEXT, anchor="lm")
    if tag:
        tw = c.tw(tag, font(11)) + 20
        c.rr([x + width - 28 - tw, y + 7, x + width - 28, y + 33], 13,
             fill=SURFACE,
             outline=blend(GREEN, LINE, 0.5) if ok else LINE, width=S)
        c.text((x + width - 28 - tw / 2, y + 20), tag, font(11),
               fill=GREEN if ok else MUTED, anchor="mm")


def render_sync():
    c = Canvas(); sidebar(c, 1)
    x, y, width = page_header(c, "Sync Center",
                              "Keep every device on one effect")
    list_panel(c, x, y, width, 300)
    rows = [("Motherboard  -  Supported", "Selected", False, False),
            ("ARGB Headers  -  Supported", "Selected", False, False),
            ("RAM  -  Detected only", "Unsupported", False, True),
            ("Peripherals  -  Not supported", "Unsupported", False, True)]
    for i, (left, tag, ok, grey) in enumerate(rows):
        if i:
            c.rect([x + 28, y + 28 + i * 56 - 8, x + width - 28,
                    y + 28 + i * 56 - 7], fill=LINE)
        list_row(c, x, y + 28 + i * 56, width, left, tag, ok, grey,
                 dot_on=not grey)
    c.text((x + 28, y + 268),
           "Only selected, supported devices sync. Unsupported devices "
           "stay grey and are never sent commands.",
           font(12), fill=MUTED)
    c.save("02-sync-center.png")


def render_studio():
    c = Canvas(); sidebar(c, 2)
    x, y, width = page_header(c, "Lighting Studio",
                              "Shape effects across every zone")
    y += strip_card(c, x, y, width) + 20
    gap = 16
    lw = (width - gap) * 6 / 11
    rw = width - gap - lw
    height = 430
    c.rr([x, y, x + lw, y + height], RADIUS, fill=SURFACE,
         outline=LINE, width=S)
    c.text((x + 20, y + 20), "Effect", font(15, "SemiBold"))
    c.text((x + 20, y + 52), "Mode", font(12), fill=MUTED)
    c.rr([x + 20, y + 74, x + lw - 20, y + 116], 10, fill=BG,
         outline=LINE, width=S)
    c.text((x + 34, y + 95), "Rainbow Wave", font(14), anchor="lm")
    c.line([(x + lw - 42, y + 91), (x + lw - 36, y + 97),
            (x + lw - 30, y + 91)], MUTED, 1.8)
    c.text((x + 20, y + 134), "Colour", font(12), fill=MUTED)
    c.text((x + lw - 20, y + 134), "Used by Static and Breathing",
           font(11), fill=MUTED, anchor="ra")
    colors = [(0xEF,0x44,0x44),(0xF9,0x73,0x16),(0xFA,0xCC,0x15),
              (0x22,0xC5,0x5E),(0x22,0xD3,0xEE),(0x3B,0x82,0xF6),
              (0x8B,0x5C,0xF6)]
    for i, colr in enumerate(colors):
        cx = x + 34 + i * 42
        if i == 6:
            c.ellipse([cx - 17, y + 149, cx + 17, y + 183],
                      outline=TEXT, width=2 * S)
        c.ellipse([cx - 14, y + 152, cx + 14, y + 180], fill=colr)
    for icon, label, pct, yy in ((icon_sun, "Brightness", 80, y + 214),
                                 (icon_gauge, "Speed", 55, y + 268)):
        icon(c, x + 28, yy, 16, ACCENT)
        c.text((x + 42, yy), label, font(13), anchor="lm")
        c.text((x + lw - 20, yy), f"{pct}%", font(12, mono=True),
               fill=MUTED, anchor="rm")
        sx, sw, sy = x + 20, lw - 40, yy + 18
        c.rr([sx, sy - 3, sx + sw, sy + 3], 3, fill=LINE)
        gradient_rr(c, [sx, sy - 3, sx + sw * pct / 100, sy + 3], 3,
                    (0x7C, 0x3A, 0xED), (0xA8, 0x55, 0xF7))
        kx = sx + sw * pct / 100
        c.ellipse([kx - 8, sy - 8, kx + 8, sy + 8], fill=TEXT,
                  outline=ACCENT, width=S)
    c.text((x + 20, y + 312),
           "Speed sets the preview; firmware effects use the "
           "controller's own speed.", font(12), fill=MUTED)
    gradient_rr(c, [x + 20, y + height - 62, x + lw - 20, y + height - 18],
                10, (0x7C, 0x3A, 0xED), (0xA8, 0x55, 0xF7))
    c.text((x + lw / 2, y + height - 40), "Apply changes",
           font(15, "SemiBold"), anchor="mm")
    rx = x + lw + gap
    c.rr([rx, y, rx + rw, y + height], RADIUS, fill=SURFACE,
         outline=LINE, width=S)
    icon_layers(c, rx + 32, y + 32, 18, ACCENT)
    c.text((rx + 48, y + 32), "Device Zones", font(17, "SemiBold"),
           anchor="lm")
    zones = [("Motherboard", "Supported", True, True),
             ("ARGB Headers", "Supported", True, True),
             ("RAM", "Detected only", False, False),
             ("Peripherals", "Not supported", False, False)]
    for i, (name, status, on, enabled) in enumerate(zones):
        zy = y + 66 + i * 76
        if i:
            c.rect([rx + 20, zy - 14, rx + rw - 20, zy - 13], fill=LINE)
        c.rr([rx + 20, zy, rx + 32, zy + 12], 3,
             fill=ACCENT if enabled else GREY if False else MUTED)
        c.text((rx + 44, zy + 2), name, font(14),
               fill=TEXT if enabled else MUTED)
        c.text((rx + 44, zy + 26), status, font(12), fill=MUTED)
        toggle(c, rx + rw - 58, zy, on=on, dim=1.0 if enabled else 0.55)
    c.save("03-lighting-studio.png")


def render_compat():
    c = Canvas(); sidebar(c, 3)
    x, y, width = page_header(c, "Compatibility",
                              "Detected controllers and protocols")
    list_panel(c, x, y, width, 470)
    rows = [("ASUS Aura Sync (motherboard)", "Partially supported", True),
            ("MSI Mystic Light", "Detected only", False),
            ("Gigabyte RGB Fusion", "Detected only", False),
            ("ASRock Polychrome", "Detected only", False),
            ("Colorful / Biostar", "Unsupported", False),
            ("CORSAIR iCUE RAM (iCUE must run)", "Compatible", True),
            ("G.SKILL / Kingston / ADATA RAM", "Detected only", False),
            ("TEAMGROUP / GeIL / Patriot RAM", "Detected only", False),
            ("Crucial / KLEVV RAM", "Unsupported", False),
            ("Keyboard / Mouse lighting", "Detected only", False)]
    for i, (left, tag, ok) in enumerate(rows):
        if i:
            c.rect([x + 28, y + 24 + i * 44 - 6, x + width - 28,
                    y + 24 + i * 44 - 5], fill=LINE)
        list_row(c, x, y + 24 + i * 44, width, left, tag, ok,
                 grey=not ok)
    c.save("04-compatibility.png")


def render_settings():
    c = Canvas(); sidebar(c, 4)
    x, y, width = page_header(c, "Settings", "App behaviour and startup")
    list_panel(c, x, y, width, 470)
    labels = ["Launch on system startup", "Start minimized",
              "Minimise to tray", "Background mode (close to tray)",
              "Automatic detection", "Automatic profile loading",
              "Event-driven detection"]
    for i, label in enumerate(labels):
        if i:
            c.rect([x + 28, y + 28 + i * 56 - 8, x + width - 28,
                    y + 28 + i * 56 - 7], fill=LINE)
        list_row(c, x, y + 28 + i * 56, width, label, "")
        toggle(c, x + width - 66, y + 28 + i * 56 + 9, on=False)
    c.text((x + 28, y + 436),
           "Automatic detection is on. Only detected devices are shown. "
           "Settings save beside the app.", font(12), fill=MUTED)
    c.save("05-settings.png")


def render_about():
    c = Canvas(); sidebar(c, 5)
    x, y, width = page_header(c, "About", "N/RGB lighting control")
    list_panel(c, x, y, width, 400)
    rows = [("Version", VERSION), ("Owner", "Musa01"),
            ("Licence", "GPL-3.0"),
            ("Motherboards", "ASUS only - others coming soon"),
            ("GitHub", "github.com/dawoodmusa01/NRGB")]
    for i, (left, tag) in enumerate(rows):
        if i:
            c.rect([x + 28, y + 28 + i * 56 - 8, x + width - 28,
                    y + 28 + i * 56 - 7], fill=LINE)
        list_row(c, x, y + 28 + i * 56, width, left, tag)
    c.text((x + 28, y + 336),
           VERSION_LABEL + " - test build. Currently works with ASUS "
           "motherboards only.", font(12), fill=MUTED)
    c.save("06-about.png")


def render_all():
    global PHASE
    render()
    render_sync()
    render_studio()
    render_compat()
    render_settings()
    render_about()
    # Animation frames: same dashboard, LED hue phase advanced.
    for idx, phase in enumerate((60, 120, 180)):
        PHASE = phase
        c = Canvas(); sidebar(c)
        x, y, width = 220 + 32, 28, W - 220 - 64
        y += header(c, x, y, width) + 24
        strip_card(c, x, y, width)
        c.save(f"anim-frame-{idx + 1}.png")
    PHASE = 0
    # Small + large window sizes (design canvas scaled, letterboxed).
    dash = Image.open(os.path.join(OUT, OUT_FILE))
    dash.resize((880, 564), Image.LANCZOS).save(
        os.path.join(OUT, "dashboard-small-880.png"))
    dash.resize((1920, 1230), Image.LANCZOS).save(
        os.path.join(OUT, "dashboard-large-1920.png"))
    print("pages + frames + sizes done")


if __name__ == "__main__":
    render_all()
