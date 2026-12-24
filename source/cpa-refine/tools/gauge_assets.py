#!/usr/bin/env python3
"""CPA Refine 1.4.0_Test: the M-mode RPM screen's pictures -> src/gauge_assets.h (do not edit by hand).

   python3 tools/gauge_assets.py src/gauge_assets.h

The owner's design (2026-12-21, previews in the project files, rpm_widget_2500_only.png), in the HUD widget's 277 x 160:
  - the shift light: 10 round lights (r 10 px, y 28, x 32 + 23.5 i), green / yellow / red (colours chosen when drawn);
  - the factory sport HUD's RPM bar, the same shape: a short slope for 0 - 2000 rpm, flat 2000 - 8000, a top line, U notches
    every 1000 from 2000, the yellow mark before 7000 and the red zone 7000 - 8000, a V at 8, square stroke numbers 2 4 6 8 above
    (no 0); the bar fills white with a short red tip;
  - under it the RPM number (stroke digits 18 px) and "rpm" on the left, "Gear" and the gear (stroke digit 29 px) on the right.
Everything is drawn at 4x by Pillow and boxed down to 1x: the coverage of each pixel. What is drawn at run time (widget_gauge.hpp):
  kGaugeStatic  the bar's lines, notches, zones, numbers and "Gear" (colour and coverage a pixel)
  kGaugeFill    the bar's fill: a pixel's coverage and its place along the bar (quarter pixels): lit when the RPM reaches it
  kGaugeLed     the lights: a pixel's light and coverage
  digits        the RPM digits 0-9 and '-', the gear's 1-8, '-', P, R and N, the word "rpm" (coverage boxes)
Fonts: DejaVu Sans Bold (the words; Bitstream Vera licence, apt fonts-dejavu-core); the digits are lines drawn here."""
import math
import os
import sys
from PIL import Image, ImageDraw, ImageFont

S = 4
W, H = 277, 160
AMB = (255, 255, 255)  # white (owner, 2026-12-21)
RED = (235, 80, 50)
YEL = (255, 200, 40)
FONT = '/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'

# square stroke digits on a 4 x 6 grid
D = {
    '0': [[(0.6, 0), (3.4, 0), (4, 0.6), (4, 5.4), (3.4, 6), (0.6, 6), (0, 5.4), (0, 0.6), (0.6, 0)]],
    '1': [[(1.2, 1), (2.4, 0), (2.4, 6)]],
    '2': [[(0, 0.8), (0.6, 0), (3.4, 0), (4, 0.6), (4, 2.4), (3.4, 3), (0.6, 3), (0, 3.6), (0, 6), (4, 6)]],
    '3': [[(0, 0), (3.4, 0), (4, 0.6), (4, 2.4), (3.4, 3), (1, 3)], [(3.4, 3), (4, 3.6), (4, 5.4), (3.4, 6), (0, 6)]],
    '4': [[(3, 6), (3, 0), (0, 4), (4, 4)]],
    '5': [[(4, 0), (0, 0), (0, 3), (3.4, 3), (4, 3.6), (4, 5.4), (3.4, 6), (0, 6)]],
    '6': [[(3.6, 0), (0.6, 0), (0, 0.6), (0, 5.4), (0.6, 6), (3.4, 6), (4, 5.4), (4, 3.6), (3.4, 3), (0, 3)]],
    '7': [[(0, 0), (4, 0), (4, 0.8), (1.4, 6)]],
    '8': [[(0.6, 0), (3.4, 0), (4, 0.6), (4, 2.4), (3.4, 3), (0.6, 3), (0, 2.4), (0, 0.6), (0.6, 0)],
          [(0.6, 3), (0, 3.6), (0, 5.4), (0.6, 6), (3.4, 6), (4, 5.4), (4, 3.6), (3.4, 3)]],
    '9': [[(4, 3), (0.6, 3), (0, 2.4), (0, 0.6), (0.6, 0), (3.4, 0), (4, 0.6), (4, 5.4), (3.4, 6), (0.4, 6)]],
    '-': [[(0.6, 3), (3.4, 3)]],
    # 1.4.3_Test (the owner): the lever's P, R and N in the gear's place
    'P': [[(0, 6), (0, 0), (3.4, 0), (4, 0.6), (4, 2.4), (3.4, 3), (0, 3)]],
    'R': [[(0, 6), (0, 0), (3.4, 0), (4, 0.6), (4, 2.4), (3.4, 3), (0, 3)], [(1.8, 3), (4, 6)]],
    'N': [[(0, 6), (0, 0), (4, 6), (4, 0)]],
}


def digits(d, s, x, y, h, w_line, col, adv=None):
    u = h / 6
    adv = adv if adv is not None else 5.6 * u
    for i, ch in enumerate(s):
        for pl in D[ch]:
            pts = [((x + i * adv + px * u) * S, (y + py * u) * S) for px, py in pl]
            d.line(pts, fill=col, width=int(w_line * S), joint='curve')


# ---- the bar's path ---------------------------------------------------------------------------------------------------------------
# 1.4.2_Test (the owner, 2026-12-23: the gear at the HUD's clipped corner): the bar, the RPM and the gear 12 px left and 5 px up, inside
# tools/hudarea.py's safe area with room to spare; the lights stay
P0, CORNER, END, R = (28, 113), (50, 77), (244, 77), 10


def path():
    ang = math.atan2(CORNER[1] - P0[1], CORNER[0] - P0[0])
    v1 = (math.cos(ang), math.sin(ang))
    t = R * math.tan(abs(ang) / 2)
    d1 = (CORNER[0] - t * v1[0], CORNER[1] - t * v1[1])
    d2 = (CORNER[0] + t, CORNER[1])
    cx, cy = d2[0], d2[1] + R
    pts = [(P0[0] + (d1[0] - P0[0]) * i / 50, P0[1] + (d1[1] - P0[1]) * i / 50) for i in range(50)]
    a0, a1 = math.atan2(d1[1] - cy, d1[0] - cx), -math.pi / 2
    pts += [(cx + R * math.cos(a0 + (a1 - a0) * i / 20), cy + R * math.sin(a0 + (a1 - a0) * i / 20)) for i in range(20)]
    pts += [(d2[0] + (END[0] - d2[0]) * i / 150, END[1]) for i in range(151)]
    return pts


PTS = path()
CUM = [0.0]
for i in range(1, len(PTS)):
    CUM.append(CUM[-1] + math.dist(PTS[i - 1], PTS[i]))
TOT = CUM[-1]
LS = CUM[70]  # the arc's end = 2000 rpm


def rl(r):
    return LS * r / 2000 if r <= 2000 else LS + (TOT - LS) * (r - 2000) / 6000


def at(length):
    for i in range(1, len(CUM)):
        if CUM[i] >= length:
            f = (length - CUM[i - 1]) / max(CUM[i] - CUM[i - 1], 1e-9)
            a, b = PTS[i - 1], PTS[i]
            n = (-(b[1] - a[1]), b[0] - a[0])
            m = math.hypot(*n) or 1
            return (a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f), (n[0] / m, n[1] / m)
    return PTS[-1], (0, 1)


def off(l0, l1, o, steps=40):
    out = []
    for k in range(steps + 1):
        p, n = at(l0 + (l1 - l0) * k / steps)
        out.append(((p[0] - n[0] * o) * S, (p[1] - n[1] * o) * S))
    return out


# ---- the layers ---------------------------------------------------------------------------------------------------------------------
def static_layer():
    """the bar without its fill, and the word Gear: RGB on black and the coverage"""
    rgb = Image.new('RGB', (W * S, H * S), (0, 0, 0))
    cov = Image.new('L', (W * S, H * S), 0)
    for im, col in ((rgb, None), (cov, 255)):
        d = ImageDraw.Draw(im)
        c = (lambda x: x) if col is None else (lambda x: col)
        d.line(off(0, TOT, 7.5), fill=c(AMB), width=int(4.2 * S), joint='curve')
        # (the yellow and red zones are not here: zone_layer(), drawn by the code from the menu's red zone, the owner 2026-12-21)
        for k in range(2, 8):
            p, n = at(rl(k * 1000))
            tx, ty = -n[1], n[0]
            # solid and shorter (owner, 2026-12-21: was a hollow U down to 6 px under the bar's centre)
            hw, lo = 2.0, (5.0 if k % 2 == 0 else 2.0)  # 2, 4, 6 longer: down to the fill's lower edge (5.3), not past it
            d.polygon([((p[0] - n[0] * 7.5 + tx * hw) * S, (p[1] - n[1] * 7.5 + ty * hw) * S),
                       ((p[0] - n[0] * 7.5 - tx * hw) * S, (p[1] - n[1] * 7.5 - ty * hw) * S),
                       ((p[0] + n[0] * lo - tx * hw) * S, (p[1] + n[1] * lo - ty * hw) * S),
                       ((p[0] + n[0] * lo + tx * hw) * S, (p[1] + n[1] * lo + ty * hw) * S)], fill=c(AMB))
        # V grooves cut into the fixed bar's top edge every 1000 rpm (owner, 2026-12-21)
        for k in range(1, 8):
            p, n = at(rl(k * 1000))
            tx, ty = -n[1], n[0]
            base, tip, half = 10.4, 5.9, 4.5
            d.polygon([((p[0] - n[0] * base + tx * half) * S, (p[1] - n[1] * base + ty * half) * S),
                       ((p[0] - n[0] * base - tx * half) * S, (p[1] - n[1] * base - ty * half) * S),
                       ((p[0] - n[0] * tip) * S, (p[1] - n[1] * tip) * S)], fill=(0, 0, 0) if col is None else 0)
        p, n = at(0)
        d.line([((p[0] - n[0] * 7.5) * S, (p[1] - n[1] * 7.5) * S), ((p[0] + n[0] * 6) * S, (p[1] + n[1] * 6) * S)],
               fill=c(AMB), width=int(2.6 * S))
        ex, ey = END
        # the V at 8: wider, thinner strokes, so its inside stays open down to the tip (owner, 2026-12-21)
        d.line([((ex - 5.5) * S, (ey - 6) * S), ((ex - 0.5) * S, (ey + 6) * S), ((ex + 4.5) * S, (ey - 6) * S)], fill=c(AMB),
               width=int(2.4 * S), joint='curve')
        for k in (2, 4, 6, 8):
            p, n = at(rl(k * 1000))
            u = 11 / 6
            tw = 4 * u
            digits(d, str(k), p[0] + (4 if k == 2 else 0) - tw / 2, p[1] - 22, 11, 2.2, c(AMB))
        fr = ImageFont.truetype(FONT, 11 * S)
        gw = d.textlength('Gear', font=fr) / S
        d.text(((224 - gw) * S, 118 * S), 'Gear', font=fr, fill=c(AMB))
    rgb = rgb.reduce(S)
    cov = cov.reduce(S)
    out = []
    for y in range(H):
        for x in range(W):
            a = cov.getpixel((x, y))
            if a < 4:
                continue
            r, g, b = rgb.getpixel((x, y))
            # the RGB image was blended on black: its colour over the coverage is the line's own colour
            out.append((y * W + x, min(255, r * 255 // a), min(255, g * 255 // a), min(255, b * 255 // a), a))
    return out


def fill_layer():
    """the fill band, drawn as quarter-pixel pieces numbered by their place along the bar (lower numbers win overlaps)"""
    idx = Image.new('I', (W * S, H * S), 0)
    d = ImageDraw.Draw(idx)
    steps = int(TOT * 4)
    for k in range(steps - 1, -1, -1):
        l0, l1 = k / 4, min(TOT, (k + 1) / 4 + 0.5)
        d.line(off(l0, l1, -1.0, steps=2), fill=k + 1, width=int(8.6 * S))
    # nothing inside the V at 8 (owner, 2026-12-21): the fill ends at its left arm
    d.rectangle([(END[0] - 6.5) * S, 0, W * S, H * S], fill=0)
    px = idx.load()
    line = [(p[0] / S, p[1] / S) for p in (off(k / 4, k / 4 + 0.01, -1.0, steps=2)[0] for k in range(steps))]
    out = []
    for y in range(H):
        for x in range(W):
            vals = []
            for sy in range(S):
                for sx in range(S):
                    v = px[x * S + sx, y * S + sy]
                    if v:
                        vals.append(v - 1)
            if len(vals) < 1:
                continue
            # its place: the nearest point of the bar's centre line, so the moving end is square to the bar on the slant too
            # (1.4.1_Test; the pieces' own numbers left a notch there)
            near = min(range(len(line)), key=lambda k: (line[k][0] - x - 0.5) ** 2 + (line[k][1] - y - 0.5) ** 2)
            out.append((y * W + x, near, len(vals) * 255 // (S * S)))
    return out


ZONE0, ZONE1 = 4000, 7800  # the zone band: the lowest menu level's yellow (4200) .. before the V at 8


def zone_layer():
    """the yellow / red zone band (under the bar's lines, over the fill): pieces numbered by their place along the bar in quarter
    pixels (as the fill's l4), coloured by the code: yellow from the blink point, red from the red zone"""
    idx = Image.new('I', (W * S, H * S), 0)
    d = ImageDraw.Draw(idx)
    k0, k1 = int(rl(ZONE0) * 4), int(rl(ZONE1) * 4)
    for k in range(k1 - 1, k0 - 1, -1):
        l0, l1 = k / 4, min(rl(ZONE1), (k + 1) / 4 + 0.5)
        d.line(off(l0, l1, -0.8, steps=2), fill=k + 1, width=int(7 * S))
    px = idx.load()
    out = []
    for y in range(H):
        for x in range(W):
            vals = [px[x * S + sx, y * S + sy] - 1 for sy in range(S) for sx in range(S) if px[x * S + sx, y * S + sy]]
            if vals:
                vals.sort()
                out.append((y * W + x, vals[len(vals) // 2], len(vals) * 255 // (S * S)))
    return out


def led_layer():
    out = []
    for i in range(10):
        cov = Image.new('L', (W * S, H * S), 0)
        d = ImageDraw.Draw(cov)
        x = 32 + i * 23.5
        d.ellipse([(x - 10) * S, (28 - 10) * S, (x + 10) * S, (28 + 10) * S], fill=255)
        cov = cov.reduce(S)
        for yy in range(8, 50):
            for xx in range(max(0, int(x) - 13), min(W, int(x) + 14)):
                a = cov.getpixel((xx, yy))
                if a >= 4:
                    out.append((yy * W + xx, i, a))
    return out


def glyph(draw_fn, box_w, box_h, pad=4):
    """a coverage box: draw_fn(d, ox, oy) draws with its origin at (ox, oy) of a padded 4x canvas; the ink box and its offset"""
    im = Image.new('L', ((box_w + 2 * pad) * S, (box_h + 2 * pad) * S), 0)
    draw_fn(ImageDraw.Draw(im), pad, pad)
    im = im.reduce(S)
    bb = im.getbbox()
    if not bb:
        return 0, 0, 0, 0, b''
    im = im.crop(bb)
    return bb[0] - pad, bb[1] - pad, im.width, im.height, im.tobytes()


SMALL_ADV = 17  # the RPM digits: 18 px, advance 16.8 rounded


def main(dst):
    st = static_layer()
    fl = fill_layer()
    zn = zone_layer()
    led = led_layer()
    small = {ch: glyph(lambda d, ox, oy, ch=ch: digits(d, ch, ox, oy, 18, 3.0, 255), 18, 22) for ch in '0123456789-'}
    big = {ch: glyph(lambda d, ox, oy, ch=ch: digits(d, ch, ox, oy, 29, 4.0, 255), 26, 32) for ch in '12345678-PRN'}
    fr = ImageFont.truetype(FONT, 11 * S)
    word = glyph(lambda d, ox, oy: d.text((ox * S, oy * S), 'rpm', font=fr, fill=255), 24, 16)
    o = []
    o.append('// generated by tools/gauge_assets.py (CPA Refine 1.4.0_Test): do not edit by hand')
    o.append('#pragma once')
    o.append('#include <stdint.h>')
    o.append('namespace cpg {')
    o.append('enum { kLs4 = %d, kTot4 = %d, kSmallAdv = %d, kSmallX = 51, kSmallY = 109, kRpmWordY = 118, kGearX = 227, kGearY = 102 };'
             % (round(LS * 4), int(TOT * 4), SMALL_ADV))
    o.append('struct StaticPx { uint16_t off; uint8_t r, g, b, a; };')
    o.append('struct FillPx { uint16_t off, l4; uint8_t a; };')
    o.append('struct LedPx { uint16_t off; uint8_t led, a; };')
    o.append('struct Bits { int8_t dx, dy; uint8_t w, h; uint16_t at; };')
    o.append('const unsigned kStaticN = %d, kFillN = %d, kLedN = %d, kZoneN = %d;' % (len(st), len(fl), len(led), len(zn)))

    def rows(items, per):
        for i in range(0, len(items), per):
            o.append('  ' + ' '.join(items[i:i + per]))
    o.append('alignas(8) const StaticPx kGaugeStatic[%d] = {' % len(st))
    rows(['{%d,%d,%d,%d,%d},' % p for p in st], 10)
    o.append('};')
    o.append('alignas(8) const FillPx kGaugeFill[%d] = {' % len(fl))
    rows(['{%d,%d,%d},' % p for p in fl], 12)
    o.append('};')
    o.append('alignas(8) const FillPx kGaugeZone[%d] = {' % len(zn))
    rows(['{%d,%d,%d},' % p for p in zn], 12)
    o.append('};')
    o.append('alignas(8) const LedPx kGaugeLed[%d] = {' % len(led))
    rows(['{%d,%d,%d},' % p for p in led], 12)
    o.append('};')
    blob = bytearray()
    entries = []
    for name, table in (('kSmall', [small[c] for c in '0123456789-']), ('kBig', [big[c] for c in '12345678-PRN']),
                        ('kWord', [word])):
        es = []
        for dx, dy, w, h, b in table:
            es.append('{%d,%d,%d,%d,%d}' % (dx, dy, w, h, len(blob)))
            blob += b
        entries.append((name, es))
    o.append('alignas(8) const uint8_t kGaugeBits[%d] = {' % len(blob))
    rows(['%d,' % v for v in blob], 32)
    o.append('};')
    o.append('// kSmall: 0-9 then \'-\'; kBig: 1-8, \'-\', P, R, N; kWord: "rpm"')
    for name, es in entries:
        o.append('alignas(8) const Bits %s[%d] = { %s };' % (name, len(es), ', '.join(es)))
    o.append('}  // namespace cpg')
    with open(dst, 'w') as f:
        f.write('\n'.join(o) + '\n')
    # plugin/gauge_bar.png: the fixed gauge as a file the owner can change (the widget reads it, else the built-in one above); the word Gear is not in it and the moving bar neither (the code draws them)
    pdir = os.path.join(os.path.dirname(os.path.abspath(dst)), '..', 'plugin')
    bar = Image.new('RGBA', (W, H), (0, 0, 0, 0))
    for off, r, g, b, a in st:
        x, y = off % W, off // W
        if not (x >= 188 and y >= 107):
            bar.putpixel((x, y), (r, g, b, a))
    bar.save(os.path.join(pdir, 'gauge_bar.png'), optimize=True)
    print('%s: static %d px, fill %d px, lights %d px, bits %d bytes' % (dst, len(st), len(fl), len(led), len(blob)))


if __name__ == '__main__':
    main(sys.argv[1] if len(sys.argv) > 1 else 'src/gauge_assets.h')
