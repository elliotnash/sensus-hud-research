#!/usr/bin/env python3
"""Draws icons/arrow.png: a bold right-pointing turn arrow for the TbT image
experiment. DimManager's SetStringImage (type=2) fopen+decodes this file and embeds
it. Kept small (64x64) and simple so the decoded image stays well under the chart
buffer even when sprayed across every item slot. White on transparent; a HUD/DIM that
composites over a dark surface shows it clearly. Needs pillow."""
import os
from PIL import Image, ImageDraw

OUT = os.path.dirname(os.path.abspath(__file__))
N = 64
WHITE = (255, 255, 255, 255)


def draw(n):
    k = 8 * n                      # supersample
    im = Image.new("RGBA", (k, k), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    cy = k / 2
    shaft_h = int(k * 0.16)        # half-thickness of the shaft
    x0 = int(k * 0.10)             # shaft start (left)
    xhead = int(k * 0.56)          # where the head begins
    xtip = int(k * 0.92)           # arrow tip (right)
    head_h = int(k * 0.34)         # half-height of the arrowhead
    # shaft
    d.rectangle([x0, cy - shaft_h, xhead, cy + shaft_h], fill=WHITE)
    # head (triangle)
    d.polygon([(xhead, cy - head_h), (xhead, cy + head_h), (xtip, cy)], fill=WHITE)
    return im.resize((n, n), Image.LANCZOS)


draw(N).save(os.path.join(OUT, "arrow.png"))
print("icons/arrow.png (%dx%d)" % (N, N))
