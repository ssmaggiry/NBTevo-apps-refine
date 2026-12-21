#!/usr/bin/env python3
"""v1.5.4: widens the v1.5.x tiles for the full screen area (x 16..1243, y 11..465) and repacks the image zip.

  python3 tools/widen_tiles.py <v1.5 images dir> <out images dir> <out MhdMaps_ALL_Images.zip>

Run once on the v1.5.3 tiles (git show 8b247bd:mhd-suite-refine/images/<id>.png); images/ now holds the result.
The frame (border, glow, corners) is stretched 9-slice style and the content (number, icon, text) is moved to the
new centre: map tiles 248x194 -> 292x226 with the content 15 % larger, the valve / cooling tiles 512x88 -> 604x92.
The header (56000), the blank (56002) and the notice line (56401) are copied as they are.
"""
import os, shutil, sys, zipfile
import numpy as np
from PIL import Image, ImageFilter

MAPS = ["56101", "56102", "56103", "56104", "56111", "56112", "56113", "56114"]
WIDE = ["56301", "56302", "56303", "56311", "56312"]
SAME = ["56000", "56002", "56401"]


def stretch(src, W, H, m=40, inset=16, scale=1.0):
    a = np.array(Image.open(src).convert("RGBA")).astype(np.int16)
    h, w, _ = a.shape
    base = a.copy()
    base[:, m:w - m] = a[:, m:m + 1]                       # no content: a clean column copied across
    diff = (np.abs(a - base).sum(2) > 6).astype(np.uint8) * 255
    diff[:inset] = 0; diff[h - inset:] = 0; diff[:, :m] = 0; diff[:, w - m:] = 0
    ys, xs = np.nonzero(diff)
    y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
    mask = Image.fromarray(diff[y0:y1, x0:x1]).filter(ImageFilter.MaxFilter(5))
    content = Image.fromarray(a[y0:y1, x0:x1].astype(np.uint8))
    rows = list(range(h // 2)) + [h // 2] * (H - h) + list(range(h // 2, h))
    cols = list(range(w // 2)) + [w // 2] * (W - w) + list(range(w // 2, w))
    out = Image.fromarray(base[np.ix_(rows, cols)].astype(np.uint8))
    if scale != 1.0:
        size = (round(content.width * scale), round(content.height * scale))
        content = content.resize(size, Image.LANCZOS)
        mask = mask.resize(size, Image.LANCZOS)
    cx = (x0 + x1) / 2 - w / 2
    cy = (y0 + y1) / 2 - h / 2
    out.paste(content, (round(W / 2 + cx * scale - content.width / 2), round(H / 2 + cy * scale - content.height / 2)), mask)
    return out


def main():
    src, dst, zpath = sys.argv[1:4]
    os.makedirs(dst, exist_ok=True)
    for i in MAPS:
        stretch(os.path.join(src, i + ".png"), 292, 226, scale=1.15).save(os.path.join(dst, i + ".png"))
    for i in WIDE:
        stretch(os.path.join(src, i + ".png"), 604, 92).save(os.path.join(dst, i + ".png"))
    for i in SAME:
        if os.path.abspath(src) != os.path.abspath(dst):
            shutil.copyfile(os.path.join(src, i + ".png"), os.path.join(dst, i + ".png"))
    with zipfile.ZipFile(zpath, "w", zipfile.ZIP_DEFLATED) as z:
        for i in sorted(MAPS + WIDE + SAME):
            info = zipfile.ZipInfo(i + ".png", (2026, 12, 21, 0, 0, 0))
            info.compress_type = zipfile.ZIP_DEFLATED
            with open(os.path.join(dst, i + ".png"), "rb") as f:
                z.writestr(info, f.read())
    size = os.path.getsize(zpath)
    print("%s: %d bytes (limit 1,024,000)" % (zpath, size))
    if size > 1024000:
        sys.exit("image zip too large")


if __name__ == "__main__":
    main()
