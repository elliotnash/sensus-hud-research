#!/usr/bin/env python3
"""Draws icons/*.png for IHU Wireless Probe: a Wi-Fi signal (a dot with expanding
arcs) over the unit's dark panel, in the four names and sizes tools/ihu-manifest.py
expects. Needs pillow."""
import os
from PIL import Image, ImageDraw

OUT = os.path.dirname(os.path.abspath(__file__))
BG = (20, 33, 46, 255)          # the unit's dark panel
WIFI = (79, 163, 216, 255)      # blue arcs
WIFI_D = (46, 104, 143, 255)    # darker blue (faint outer arc)
DOT = (238, 241, 244, 255)      # light source dot


def draw(n, tile):
    k = 8 * n                    # supersample
    im = Image.new("RGBA", (k, k), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    if tile:
        d.rounded_rectangle([0, 0, k - 1, k - 1], k // 8, fill=BG)
    m = 0.17 * k                 # margin so it never covers the name in the menu
    # the Wi-Fi source sits low-centre; arcs sweep up and out from it
    cx = k / 2
    cy = k - m - 0.05 * k
    lw = max(3, int(k * 0.052))
    # three arcs (near -> far), from upper-left (225 deg) to upper-right (315 deg)
    for i, (rr, col) in enumerate(((0.26, WIFI), (0.43, WIFI), (0.60, WIFI_D))):
        r = rr * (k - 2 * m)
        d.arc([cx - r, cy - r, cx + r, cy + r], 225, 315, fill=col, width=lw)
    # the source dot
    dr = max(4, int(k * 0.055))
    d.ellipse([cx - dr, cy - dr, cx + dr, cy + dr], fill=DOT)
    return im.resize((n, n), Image.LANCZOS)


for name, n, tile in (("app_pane", 84, False), ("icon", 84, False), ("mini", 80, False), ("tile", 176, True)):
    draw(n, tile).save(os.path.join(OUT, name + ".png"))
    print("icons/%s.png (%dx%d)" % (name, n, n))
