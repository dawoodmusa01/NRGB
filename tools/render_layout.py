#!/usr/bin/env python3
"""N/RGB home dashboard layout render (Version 0.14.0).

Exact mirror render of Dawood's design (index.html from index.zip):
220px sidebar, Dashboard header with Lighting enabled pill, Live preview
strip card with 36 rainbow LEDs, and the 4 device cards. This is a
design render, not a screenshot of the running app.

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


def font(size, weight="Regular", mono=False):
    name = ("NotoSansMono-" if mono else "NotoSans-") + weight + ".ttf"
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

    def save(self):
        os.makedirs(OUT, exist_ok=True)
        path = os.path.join(OUT, OUT_FILE)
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


def sidebar(c):
    # aside: width 220, padding 24px 14px, border-right 1px line.
    c.rect([219, 0, 220, H], fill=LINE)

    # Brand: 28px logo tile, "N/RGB" with accent slash.
    c.rr([24, 24, 52, 52], 8, fill=ACCENT)
    c.text((38, 38), "N", font(13, "Bold"), fill=BG, anchor="mm")
    bf = font(16, "Bold")
    x = 62
    for part, col in (("N", TEXT), ("/", ACCENT), ("RGB", TEXT)):
        c.text((x, 38), part, bf, fill=col, anchor="lm")
        x += c.tw(part, bf)

    # Nav: buttons 39px tall (9px padding + 21px line), 2px gap.
    nav = [("Home", icon_home, True), ("Sync Center", icon_sync, False),
           ("Lighting Studio", icon_bulb, False),
           ("Compatibility", icon_shield, False),
           ("Settings", icon_gear, False), ("About", icon_info, False)]
    y = 80  # 24 padding + 28 brand + 28 gap
    for label, icon, active in nav:
        if active:
            c.rr([14, y, 206, y + 39], 10, fill=blend(ACCENT, BG, 0.12))
        icon(c, 14 + 12 + 9, y + 19.5, 18, ACCENT if active else MUTED)
        c.text((14 + 12 + 18 + 12, y + 19.5), label, font(14),
               fill=TEXT if active else MUTED, anchor="lm")
        y += 41

    # Side foot, pinned to the bottom (margin-top: auto).
    fy = H - 24 - 64
    c.rr([14, fy, 206, fy + 64], 12, fill=BG, outline=LINE, width=S)
    dot(c, 14 + 12 + 3.5, fy + 12 + 9)
    c.text((14 + 12 + 7 + 8, fy + 12 + 9), "Service running",
           font(12, "Medium"), fill=TEXT, anchor="lm")
    c.text((26, fy + 12 + 18 + 4 + 9), "v" + VERSION + " · 4 devices",
           font(12, mono=True), fill=MUTED, anchor="lm")


def header(c, x, y, width):
    """Dashboard title + subtitle + Lighting enabled pill. Returns height."""
    c.rr([x, y, x + 5, y + 52], 2, fill=ACCENT)
    c.text((x + 18, y), "Dashboard", font(30, "Bold"), anchor="la")
    c.text((x + 18, y + 40), "Your lighting setup at a glance", font(14),
           fill=MUTED, anchor="la")
    # Small ASUS-only note in the subtitle area.
    c.text((x + 18, y + 62),
           "ASUS motherboards only for now - other motherboards coming soon",
           font(11), fill=MUTED, anchor="la")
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
    """Live preview card: head row + 36 rainbow LEDs. Returns height."""
    height = 20 + 18 + 14 + 34 + 20
    c.rr([x, y, x + width, y + height], RADIUS, fill=SURFACE,
         outline=LINE, width=S)
    c.text((x + 20, y + 20 + 9), "LIVE LIGHTING PREVIEW", font(12),
           fill=MUTED, anchor="lm")
    c.text((x + width - 20, y + 20 + 9), "Rainbow Wave · 80%",
           font(12, mono=True), fill=MUTED, anchor="rm")

    # Strip: 36 columns, 5px gap, 34px tall, radius 4. Rainbow Wave at
    # 80% brightness, hue stepping 10 degrees per LED (design JS).
    sx, sy = x + 20, y + 20 + 18 + 14
    led_w = (width - 40 - 35 * 5) / 36
    colors = []
    for i in range(36):
        r, g, b = colorsys.hls_to_rgb((i * 10 % 360) / 360, 0.58, 0.85)
        colors.append(tuple(round(v * 255 * 0.8) for v in (r, g, b)))

    # Soft glow under the LEDs (design box-shadow), then the LEDs.
    glow = Image.new("RGB", (W * S, H * S), (0, 0, 0))
    gd = ImageDraw.Draw(glow)
    for i, col in enumerate(colors):
        lx = sx + i * (led_w + 5)
        gd.rounded_rectangle(
            [lx * S, sy * S, (lx + led_w) * S, (sy + 34) * S],
            radius=4 * S, fill=tuple(round(v * 0.45) for v in col))
    glow = glow.filter(ImageFilter.GaussianBlur(4 * S))
    c.img = ImageChops.lighter(c.img, glow)
    c.d = ImageDraw.Draw(c.img, "RGBA")
    for i, col in enumerate(colors):
        lx = sx + i * (led_w + 5)
        c.rr([lx, sy, lx + led_w, sy + 34], 4, fill=col)
    return height


def device_card(c, x, y, width, icon, name, meta, status, detail,
                on, disabled):
    """One device card; disabled cards render at 55% opacity (greyed)."""
    dim = 0.55 if disabled else 1.0

    def col(base):
        return blend(base, BG, dim)

    height = 18 + 36 + 16 + 22 + 18 + 16 + 12 + 18 + 18
    c.rr([x, y, x + width, y + height], RADIUS, fill=col(SURFACE),
         outline=col(LINE), width=S)
    # Icon tile + toggle.
    c.rr([x + 18, y + 18, x + 54, y + 54], 10, outline=col(LINE), width=S)
    icon(c, x + 36, y + 36, 18, col(ACCENT))
    toggle(c, x + width - 18 - 38, y + 18 + 7, on=on, dim=dim)
    # Name + meta.
    c.text((x + 18, y + 18 + 36 + 16), name, font(15, "Medium"),
           fill=col(TEXT), anchor="la")
    c.text((x + 18, y + 18 + 36 + 16 + 23), meta, font(12),
           fill=col(MUTED), anchor="la")
    # Status row with top border.
    sy = y + height - 18 - 18
    c.rect([x + 18, sy - 12, x + width - 18, sy - 11], fill=col(LINE))
    dot(c, x + 18 + 3.5, sy + 9, on=on, dim=dim)
    c.text((x + 18 + 7 + 8, sy + 9), status, font(12),
           fill=col(MUTED), anchor="lm")
    c.text((x + width - 18, sy + 9), detail, font(12, mono=True),
           fill=col(MUTED), anchor="rm")
    return height


def lower_panels(c, x, y, width):
    """Lighting Studio + Device zones, exactly as the v0 design."""
    gap = 16
    lw = (width - gap) * 6 / 11
    rw = width - gap - lw
    height = 322
    # Left: Lighting Studio
    c.rr([x, y, x + lw, y + height], RADIUS, fill=SURFACE,
         outline=LINE, width=S)
    c.text((x + 20, y + 18), "Lighting Studio", font(20, "SemiBold"))
    c.text((x + 20, y + 72), "Effect", font(14), fill=MUTED)
    ex = x + 110
    c.rr([ex, y + 58, x + lw - 20, y + 100], 10, fill=BG,
         outline=LINE, width=S)
    c.ellipse([ex + 13, y + 70, ex + 31, y + 88], fill=ACCENT)
    c.ellipse([ex + 17, y + 74, ex + 27, y + 84], fill=(0x22, 0xD3, 0xEE))
    c.text((ex + 42, y + 79), "Rainbow Wave", font(14), anchor="lm")
    c.text((x + lw - 42, y + 79), "v", font(14), fill=MUTED, anchor="mm")
    colors = [(0xEF,0x44,0x44),(0xF9,0x73,0x16),(0xFA,0xCC,0x15),
              (0x22,0xC5,0x5E),(0x22,0xD3,0xEE),(0x3B,0x82,0xF6),
              (0x8B,0x5C,0xF6)]
    for i, col in enumerate(colors):
        cx = x + 36 + i * 46
        c.ellipse([cx - 16, y + 116, cx + 16, y + 148], fill=col)
    for label, pct, yy in (("Brightness", 80, y + 177),
                           ("Speed", 55, y + 225)):
        c.text((x + 20, yy), label, font(14), fill=MUTED, anchor="lm")
        sx, sw = x + 110, lw - 110 - 58
        c.rr([sx, yy - 3, sx + sw, yy + 3], 3, fill=LINE)
        c.rr([sx, yy - 3, sx + sw * pct / 100, yy + 3], 3, fill=ACCENT)
        kx = sx + sw * pct / 100
        c.ellipse([kx - 9, yy - 9, kx + 9, yy + 9], fill=TEXT,
                  outline=ACCENT, width=S)
        c.text((x + lw - 20, yy), f"{pct}%", font(13), anchor="rm")
    c.rr([x + 20, y + 258, x + lw - 20, y + 306], 10, fill=ACCENT)
    c.text((x + lw / 2, y + 282), "Apply changes",
           font(15, "SemiBold"), anchor="mm")
    # Right: Device zones, three honest rows, RAM grey.
    rx = x + lw + gap
    c.rr([rx, y, rx + rw, y + height], RADIUS, fill=SURFACE,
         outline=LINE, width=S)
    c.text((rx + 20, y + 18), "Device zones", font(20, "SemiBold"))
    zones = [(icon_chip, "Motherboard", "RGB Zone 1", "Active", False),
             (icon_argb, "ARGB Headers", "RGB Zone 2", "Active", False),
             (icon_ram, "RAM", "RGB Zone 3 - detected only",
              "Detected only", True)]
    for i, (icon, name, sub, status, grey) in enumerate(zones):
        zy = y + 62 + i * 82
        dim = 0.55 if grey else 1.0
        def col(base, dim=dim):
            return blend(base, BG, dim)
        c.rr([rx + 16, zy, rx + rw - 16, zy + 72], 12,
             fill=col(SURFACE), outline=col(LINE), width=S)
        icon(c, rx + 50, zy + 36, 22, col(ACCENT if not grey else MUTED))
        c.text((rx + 78, zy + 16), name, font(15, "Medium"),
               fill=col(TEXT))
        c.text((rx + 78, zy + 40), sub, font(12), fill=col(MUTED))
        dot(c, rx + rw - 152, zy + 36, on=not grey, dim=dim)
        c.text((rx + rw - 142, zy + 36), status, font(13),
               fill=col(GREEN if not grey else MUTED), anchor="lm")
        c.text((rx + rw - 28, zy + 36), ">", font(16),
               fill=col(MUTED), anchor="mm")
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
        (icon_chip, "Motherboard", "ASUS", "Supported", "3 zones", True, False),
        (icon_argb, "ARGB Headers", "3 × 5V 3-pin", "Connected",
         "3 headers", True, False),
        (icon_ram, "RAM", "Detected only - control pending",
         "Detected only", "pending", False, True),
        (icon_keyboard, "Peripherals", "Keyboard · Mouse · Mousepad",
         "Detected only", "3 devices", False, True),
    ]
    card_w = (width - 3 * 16) / 4
    card_h = 0
    for i, (icon, name, meta, status, detail, on, disabled) in enumerate(cards):
        card_h = device_card(c, x + i * (card_w + 16), y, card_w,
                    icon, name, meta, status, detail, on, disabled)
    lower_panels(c, x, y + card_h + 24, width)
    c.save()


if __name__ == "__main__":
    render()
