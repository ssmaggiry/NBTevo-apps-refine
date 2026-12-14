#!/usr/bin/env python3
"""Cuts the galloping horse (normal) and winged unicorn (sports+) out of two glow-on-dark GIFs and writes them
into the TaxiMeter art archive as the sprite frames (TAXI_IMG_HORSE / TAXI_IMG_UNICORN, TAXI_SPRITE_FRAMES each).

  python3 make_taxi_sprite_art.py --horse horse.gif --unicorn unicorn.gif --art-in in.zip --out out.zip

The GIFs have a dark background with a faint dot pattern and a watermark in the lower right corner; both are cut
away: the crop box stays left of the watermark, and the dark floor of the background becomes transparent. The glow
keeps its look when drawn over the dark screen (colour = glow / alpha, so colour + background stays the same).
"""
import argparse, io, re, sys, zipfile
import numpy as np
from PIL import Image

HERE = __import__("os").path.dirname(__import__("os").path.abspath(__file__))
HEADER = HERE + "/../native/src/common/taxi_meter.h"
SRC_BASE = 58000
SLOT = (276, 176)
CROP = (85, 12, 500, 340)      # left, top, right, bottom in the 640x360 source: the animal incl. hanging wing, no watermark
FLOOR, FULL = 55.0, 80.0


def header_int(name):
    t = open(HEADER, encoding="utf-8").read()
    m = re.search(rf"\b{name}\s*=\s*TAXI_IMG_BASE\s*\+\s*(\d+)", t)
    return int(m.group(1))


def frames_of(path, count):
    im = Image.open(path)
    n = im.n_frames
    out = []
    for i in range(count):
        im.seek(int(round(i * n / count)) % n)
        out.append(im.convert("RGB").crop(CROP))
    return out


def cut(frame):
    rgb = np.asarray(frame).astype(np.float32)
    p = np.clip(rgb - FLOOR, 0, None)                     # premultiplied glow, background noise removed
    a = np.clip(p.max(axis=2) / (FULL - FLOOR + 25.0), 0, 1)
    w, h = frame.size
    s = min(SLOT[0] / w, SLOT[1] / h)
    nw, nh = max(1, round(w * s)), max(1, round(h * s))
    chans = [Image.fromarray(p[..., k], "F").resize((nw, nh), Image.LANCZOS) for k in range(3)]
    alpha = Image.fromarray(a, "F").resize((nw, nh), Image.LANCZOS)
    P = np.stack([np.asarray(c) for c in chans], axis=2)
    A = np.clip(np.asarray(alpha), 0, 1)
    C = np.where(A[..., None] > 0.02, P / np.maximum(A[..., None], 0.02), 0)
    rgba = np.dstack([np.clip(C, 0, 255), A * 255]).astype(np.uint8)
    canvas = Image.new("RGBA", SLOT, (0, 0, 0, 0))
    canvas.alpha_composite(Image.fromarray(rgba, "RGBA"), ((SLOT[0] - nw) // 2, (SLOT[1] - nh) // 2))
    return canvas


def _premult(img):
    a = np.asarray(img.convert("RGBA")).astype(np.float32)
    return a[..., :3] * (a[..., 3:4] / 255.0), a[..., 3] / 255.0


def transform_frames(horse, unicorn, stages=8):
    """Sports+ transformation (TAXI_IMG_FX + 0..7, drawn additively over the dark screen): the cyan horse charges up
    and turns white-hot, a flash with a shock ring, short rays and sparkles hides it, and the orange unicorn
    emerges from the light. Everything is elliptical and fades out before the image border, so nothing clips."""
    W, H = SLOT
    cx, cy = W / 2.0, H / 2.0
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    dx, dy = xx - cx, yy - cy
    ex, ey = 1.0, 1.35                                    # slot is wide: stretch the metric so the ring fits
    r = np.sqrt((dx / ex) ** 2 + (dy * ey) ** 2)
    ang = np.arctan2(dy * ey, dx / ex)
    edge = np.clip(np.minimum.reduce([xx, W - 1 - xx, yy, H - 1 - yy]) / 14.0, 0, 1)   # soft fade on all four borders
    hp, ha = _premult(horse)
    up, ua = _premult(unicorn)
    rng = np.random.RandomState(11)
    stars = [(rng.uniform(0, 2 * np.pi), rng.uniform(0.35, 1.0), rng.uniform(5.0, 11.0)) for _ in range(14)]
    gold = np.array([255, 232, 150], np.float32)
    #       horse unicorn white flash sigma rays ring_r  stars streak
    plan = [(1.00, 0.00, 0.15, 0.00, 30, 0.00,   0, 0.00, 0.00),
            (1.00, 0.00, 0.55, 0.30, 36, 0.20,   0, 0.20, 0.00),
            (0.70, 0.00, 0.90, 0.70, 44, 0.70,  22, 0.60, 0.10),
            (0.10, 0.00, 0.60, 1.00, 56, 1.00,  50, 1.00, 0.35),
            (0.00, 0.30, 0.80, 1.00, 60, 1.00,  84, 1.00, 0.65),
            (0.00, 0.75, 0.50, 0.65, 50, 0.70, 110, 1.00, 0.90),
            (0.00, 1.00, 0.20, 0.25, 36, 0.25, 132, 0.60, 1.00),
            (0.00, 1.00, 0.00, 0.04, 26, 0.00,   0, 0.15, 0.00)]
    srng = np.random.RandomState(5)
    streaks = [(srng.uniform(0, 2 * np.pi), srng.uniform(0.55, 1.0), srng.uniform(14, 34), srng.rand() < 0.45) for _ in range(34)]
    out = []
    for hw, uw, white, fl, sig, rays, ring, st, sk in plan[:stages]:
        P = hp * hw + up * uw
        if white:
            P = P + (np.minimum(255.0, P.sum(axis=2, keepdims=True) * 0.6 + 70.0) * (ha * hw + ua * uw)[..., None] * white)
        P = P + (np.exp(-(r / sig) ** 2 / 2.0) * fl)[..., None] * gold
        if rays:
            k = np.abs(((ang * 6.0 / np.pi) + 0.5) % 1.0 - 0.5)       # 12 rays
            ray = np.exp(-(k / 0.07) ** 2) * np.clip(1.0 - r / 105.0, 0, 1) ** 1.5 * rays * (r > 10)
            P = P + ray[..., None] * np.array([255, 245, 200], np.float32) * 0.9
        if ring:
            P = P + (np.exp(-((r - ring) / 4.0) ** 2) * np.clip(1.15 - ring / 125.0, 0, 1))[..., None] * gold
        if ring > 40:
            r2 = ring * 0.62
            P = P + (np.exp(-((r - r2) / 3.0) ** 2) * 0.6)[..., None] * np.array([255, 150, 70], np.float32)
        if sk:
            for a0, spd, ln, cy_ in streaks:                  # sparks flying outwards: short bright dashes, some cyan
                rc = 18 + 105 * sk * spd
                da = np.abs(((ang - a0 + np.pi) % (2 * np.pi)) - np.pi)
                perp = da * np.maximum(r, 1.0)
                dash = np.exp(-(perp / 2.2) ** 2) * np.exp(-((r - rc) / (ln * 0.5)) ** 2) * (1.0 - 0.5 * sk)
                col = np.array([140, 255, 255] if cy_ and sk < 0.6 else [255, 170, 80], np.float32)
                P = P + dash[..., None] * col * 1.7
        if st:
            reach = 0.45 + 0.55 * (ring / 118.0 if ring else 0.3)
            for a0, rad, sz in stars:
                sx = cx + np.cos(a0) * 118 * rad * reach * 1.15
                sy = cy + np.sin(a0) * 118 * rad * reach * 0.75
                ddx, ddy = np.abs(xx - sx), np.abs(yy - sy)
                cross = np.exp(-(np.minimum(ddx, ddy) / 0.9) ** 2) * np.exp(-(np.maximum(ddx, ddy) / sz) ** 2)
                core = np.exp(-((ddx ** 2 + ddy ** 2) / (sz * 0.28) ** 2))
                P = P + ((cross + core * 0.8) * st)[..., None] * np.array([255, 245, 205], np.float32)
        P = np.clip(P * edge[..., None], 0, 255)
        a = np.clip(P.max(axis=2) / 60.0, 0, 1)
        C = np.where(a[..., None] > 0.02, P / np.maximum(a[..., None], 0.02), 0)
        out.append(Image.fromarray(np.dstack([np.clip(C, 0, 255), a * 255]).astype(np.uint8), "RGBA"))
    return out


def fit_like_horse(img, width=212, bottom=156):
    """The resting picture is framed tighter than the galloping frames; scale it so the animal ends up as big as the
    galloping one (about 210 px wide, feet near the same baseline) and the two do not jump in size."""
    box = img.split()[3].point(lambda v: 255 if v > 20 else 0).getbbox()
    sub = img.crop(box)
    f = min(width / sub.width, 150.0 / sub.height)
    sub = sub.resize((max(1, round(sub.width * f)), max(1, round(sub.height * f))), Image.LANCZOS)
    out = Image.new("RGBA", SLOT, (0, 0, 0, 0))
    out.alpha_composite(sub, ((SLOT[0] - sub.width) // 2, max(0, bottom - sub.height)))
    return out


def winged_rest(rest_sport, unicorn):
    """Lying orange horse + the wings and horn of the unicorn frame = the resting unicorn (sports+ while stopped)."""
    W, H = SLOT
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    up, ua = _premult(unicorn)
    rp, ra = _premult(rest_sport)
    def soft(m, f=5.0): return np.clip(m, 0, 1)
    wing = np.clip((172 - xx) / 8.0, 0, 1) * np.clip((80 - yy) / 8.0, 0, 1)                  # wings: left of the neck, above the back
    horn = np.clip((xx - 200) / 4.0, 0, 1) * np.clip((yy - 0) / 4.0, 0, 1) * np.clip((46 - yy) / 6.0, 0, 1)
    def shifted(arr, dx, dy):
        return np.roll(np.roll(arr, dy, axis=0), dx, axis=1)
    wp = up * wing[..., None]
    hp_ = shifted(up * horn[..., None], 6, 9)
    P = np.clip(rp + shifted(wp, 0, 2) + hp_, 0, 255)
    a = np.clip(P.max(axis=2) / 60.0, 0, 1)
    C = np.where(a[..., None] > 0.02, P / np.maximum(a[..., None], 0.02), 0)
    return Image.fromarray(np.dstack([np.clip(C, 0, 255), a * 255]).astype(np.uint8), "RGBA")


REST_CROP = (250, 140, 1070, 640)   # resting horse in the 1365x768 picture, left of the watermark


def to_orange(img):
    """cyan glow -> orange glow (hue turned by about 135 degrees), alpha untouched"""
    r, g, b, al = img.split()
    h, s, v = Image.merge("RGB", (r, g, b)).convert("HSV").split()
    h = h.point(lambda x: (x - 106) % 256)        # cyan (~180 deg) -> orange (~40 deg)
    out = Image.merge("HSV", (h, s, v)).convert("RGB")
    out.putalpha(al)
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--horse", required=True); ap.add_argument("--unicorn", required=True)
    ap.add_argument("--rest", help="picture of the resting horse shown while the ride is ended (cyan; the sports+ one is hue-shifted to orange)")
    ap.add_argument("--art-in", required=True); ap.add_argument("--out", required=True)
    a = ap.parse_args()
    n = int(re.search(r"#define\s+TAXI_SPRITE_FRAMES\s+(\d+)", open(HEADER, encoding="utf-8").read()).group(1))
    new = {}
    for gif, name in ((a.horse, "TAXI_IMG_HORSE"), (a.unicorn, "TAXI_IMG_UNICORN")):
        base = header_int(name)
        for i, fr in enumerate(frames_of(gif, n)):
            new[SRC_BASE + base + i] = cut(fr)
    fx = transform_frames(new[SRC_BASE + header_int("TAXI_IMG_HORSE")], new[SRC_BASE + header_int("TAXI_IMG_UNICORN") + 1])
    for i, im in enumerate(fx):
        new[SRC_BASE + header_int("TAXI_IMG_FX") + i] = im
    if a.rest:
        rest = fit_like_horse(cut(Image.open(a.rest).convert("RGB").crop(REST_CROP)))
        new[SRC_BASE + header_int("TAXI_IMG_REST_NORMAL")] = rest
        rest_sport = winged_rest(to_orange(rest), new[SRC_BASE + header_int("TAXI_IMG_UNICORN") + 1])
        new[SRC_BASE + header_int("TAXI_IMG_REST_SPORT")] = rest_sport
        for i, im in enumerate(transform_frames(rest, rest_sport)):         # the same transformation, lying down
            new[SRC_BASE + header_int("TAXI_IMG_FXREST") + i] = im
    with zipfile.ZipFile(a.art_in) as zi, zipfile.ZipFile(a.out, "w", zipfile.ZIP_DEFLATED) as zo:
        for it in zi.infolist():
            m = re.fullmatch(r"(\d+)\.png", it.filename)
            if m and int(m.group(1)) in new:
                continue
            zo.writestr(it, zi.read(it.filename))
        for num, img in sorted(new.items()):
            b = io.BytesIO(); img.save(b, "PNG", optimize=True); zo.writestr(f"{num}.png", b.getvalue())
    print(f"wrote {len(new)} sprite frames -> {a.out}")


main()
