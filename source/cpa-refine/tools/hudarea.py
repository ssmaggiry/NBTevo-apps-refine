#!/usr/bin/env python3
"""The G30 HUD picture area (277 x 160, CPA Refine's PiP), measured in HMIEmu g30-high (005_010_007, 2026-12-17):
the picture shows 1:1 at x 402, y 161.5 of the HUD's 800 x 480 frame, with soft edges and the speed base over its bottom.

  python3 hg/hud/hudarea.py template out.png             the 277 x 160 guide: clear / soft / hidden (scale 3)
  python3 hg/hud/hudarea.py preview pic.png out.png [bg]  the picture as the HUD shows it; bg = an HMIEmu hud.png
                                                         taken with the picture shown (else a plain black HUD)
Measured from a ruler grid (labels on) and a full-screen test picture (labels off); on the car: not checked yet."""
import sys
import numpy as np
from PIL import Image, ImageDraw

W, H = 277, 160
ORIGIN = (402, 161.5)          # where the picture's top-left lands in the HUD frame
SAFE = (15, 10, 262, 138)      # fully clear: x0, y0, x1, y1 (inclusive)
HIDDEN_FROM_Y = 150            # rows from here are under the speed base


def alpha():
    """per-pixel visibility 0..1 (measured fades, smoothed)"""
    x = np.arange(W, dtype=float); y = np.arange(H, dtype=float)
    cx = np.clip(np.minimum((x + 1) / 16.0, (W - 1 - x) / 15.0), 0, 1)
    top = np.clip(0.5 + y / 20.0, 0, 1)
    bot = np.clip((HIDDEN_FROM_Y - y) / 12.0, 0, 1)
    return np.outer(np.minimum(top, bot), cx)


def template(out):
    a = alpha()
    rgb = np.zeros((H, W, 3), np.uint8)
    rgb[a >= 0.95] = (40, 150, 70)
    rgb[(a > 0.3) & (a < 0.95)] = (190, 150, 30)
    rgb[a <= 0.3] = (150, 40, 40)
    im = Image.fromarray(rgb).resize((W * 3, H * 3), Image.NEAREST)
    d = ImageDraw.Draw(im)
    for gx in range(0, W, 10):
        d.line([(gx * 3, 0), (gx * 3, H * 3)], fill=(0, 0, 0) if gx % 50 else (255, 255, 255), width=1)
    for gy in range(0, H, 10):
        d.line([(0, gy * 3), (W * 3, gy * 3)], fill=(0, 0, 0) if gy % 50 else (255, 255, 255), width=1)
    x0, y0, x1, y1 = SAFE
    d.rectangle([x0 * 3, y0 * 3, x1 * 3 + 2, y1 * 3 + 2], outline=(255, 255, 255), width=2)
    im.save(out)


def preview(pic, out, bg=None):
    p = np.asarray(Image.open(pic).convert('RGB').resize((W, H)), float)
    frame = np.asarray(Image.open(bg).convert('RGB'), float) if bg else np.zeros((480, 800, 3))
    ox, oy = int(round(ORIGIN[0])), int(round(ORIGIN[1]))
    region = frame[oy:oy + H, ox:ox + W].copy()
    if bg:   # keep only the base's grey line from the background inside the picture's place
        grey = (region.max(-1) > 50) & (np.ptp(region, -1) < 30)
        grey[:HIDDEN_FROM_Y - 4] = False
        region[~grey] = 0
    a = alpha()[..., None]
    region = np.maximum(region, p * a * 0.93)
    frame = frame.copy(); frame[oy:oy + H, ox:ox + W] = region
    Image.fromarray(np.clip(frame, 0, 255).astype(np.uint8)).save(out)


if __name__ == '__main__':
    a = sys.argv[1:]
    if a[:1] == ['template'] and len(a) == 2: template(a[1])
    elif a[:1] == ['preview'] and len(a) in (3, 4): preview(a[1], a[2], a[3] if len(a) == 4 else None)
    else: sys.exit(__doc__)
