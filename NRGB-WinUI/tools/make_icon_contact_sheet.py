#!/usr/bin/env python3
"""Icon contact sheet at production sizes (forensic audit phase 2).

Renders every mock icon kind at 14/16/18/20/24/32/40 px on the
sidebar surface so optical centring / clipping can be eyeballed.
This is a mock render of the recreated geometry, not a Windows
screenshot and not original Lucide SVG artwork.
"""
import pathlib
import sys

sys.path.insert(0, str(pathlib.Path(__file__).parent))
import make_mocks as m  # noqa: E402

KINDS = ["home", "refresh", "palette", "shield-check", "gear",
         "info", "cpu", "cable", "ram", "keyboard", "mouse",
         "headphones", "fan", "power", "rotate-ccw", "shield-alert",
         "sun", "gauge", "wand", "bulb", "layers", "check", "x", "plus",
         "chevron-down", "activity", "heart", "history", "sliders",
         "bookmark", "zap", "mousepad", "moon"]
SIZES = [14, 16, 18, 20, 24, 32, 40]


def main():
    cols = len(SIZES)
    cell_w, cell_h = 150, 76
    c = m.Canvas(70 + len(KINDS) * cell_h, bg=m.SIDEBAR)
    c.text_line(24, 16, 28, "NRGB icon contact sheet (mock render)",
                18, 700, m.TEXT)
    for j, size in enumerate(SIZES):
        c.text_line(180 + j * cell_w + 40, 44, 18, f"{size}px",
                    13, 600, m.MUTED)
    for i, kind in enumerate(KINDS):
        y = 70 + i * cell_h
        c.text_line(24, y + 24, 20, kind, 13, 500, m.NAV_INACTIVE)
        for j, size in enumerate(SIZES):
            cx = 180 + j * cell_w + cell_w / 2
            cy = y + cell_h / 2
            c.rr((cx - 26, cy - 26, cx + 26, cy + 26), 10,
                 outline=m.BORDER)
            try:
                m.icon(c, kind, cx, cy, size, (230,233,245), accent_colour=m.PRIMARY)
            except Exception as exc:  # unknown kind: label, never fake
                c.text_line(cx - 20, cy - 8, 16, "?", 13, 600, m.AMBER)
                print(f"unknown icon kind {kind}: {exc}")
    out = pathlib.Path(__file__).parent.parent / "docs" / "mocks"
    out.mkdir(parents=True, exist_ok=True)
    dest = out / "icon-contact-sheet.png"
    c.img.save(dest)
    print(f"wrote {dest} {c.img.size}")
    yf = pathlib.Path.home() / "workspace" / "your_files"
    if yf.is_dir():
        c.img.save(yf / "NRGB-Icon-ContactSheet.png")
        print("wrote your_files copy")


if __name__ == "__main__":
    main()
