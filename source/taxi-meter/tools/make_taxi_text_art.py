#!/usr/bin/env python3
"""Adds the text pieces of the original design (surcharge summary under the gauge, "base distance / next 100 won"
readout under the horse) to the TaxiMeter art archive. The head unit shows images only, so the text is pre-drawn:
a handful of strings, one small digit set and a unit. Needs a Korean-capable font (Noto Sans CJK Bold by default).

  python3 make_taxi_text_art.py --art-in TaxiMeter_ALL_Images.orig.zip --out TaxiMeter_ALL_Images.art.zip [--font file.ttc]

Sizes and numbers come from the header (TAXI_IMG_*), so they cannot drift from the core.
"""
import argparse, glob, io, os, re, sys, zipfile
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
HEADER = os.path.join(HERE, "..", "native", "src", "common", "taxi_meter.h")
SRC_BASE = 58000
SS = 4   # supersampling
LOGO_W, LOGO_CX, LOGO_CY = 225, 414, 172   # logo width and centre in layout pixels (between the horse and the fare)
NEXT_W = 10   # width of one character slot of the base-distance readout
FOOTER_X, FOOTER_RIGHT = 480, 986   # footer image position, and where its text should end
GAUGE_W, GAUGE_H = 374, 14   # gauge = width of the longest surcharge line (all surcharges on, 370 px) + 4; its right end is the right end of the won sign


def header_ids(path):
    vals = {}
    for name, num in re.findall(r"\b(TAXI_IMG_\w+)\s*=\s*TAXI_IMG_BASE\s*\+\s*(\d+)", open(path, encoding="utf-8").read()):
        vals[name] = int(num)
    return vals


def find_font(explicit):
    cands = [explicit] if explicit else []
    cands += glob.glob("/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc") + glob.glob("/usr/share/fonts/**/NotoSansKR*Bold*", recursive=True) \
        + glob.glob("C:/Windows/Fonts/malgunbd.ttf") + glob.glob("/System/Library/Fonts/AppleSDGothicNeo.ttc")
    for c in cands:
        if c and os.path.exists(c):
            return c
    sys.exit("no Korean-capable bold font found; pass --font")


def load_font(path, px):
    size = px * SS
    if path.lower().endswith(".ttc"):
        for idx in range(8):          # pick the Korean face of a CJK collection
            try:
                f = ImageFont.truetype(path, size, index=idx)
            except OSError:
                break
            if "KR" in " ".join(f.getname()) or "Korean" in " ".join(f.getname()):
                return f
        return ImageFont.truetype(path, size, index=0)
    return ImageFont.truetype(path, size)


def text_image(w, h, text, font, color, align):
    im = Image.new("RGBA", (w * SS, h * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    l, t, r, b = d.textbbox((0, 0), text, font=font)
    tw = r - l
    x = {"left": 2 * SS, "right": w * SS - tw - 2 * SS, "center": (w * SS - tw) // 2}[align] - l
    d.text((x, (h * SS - (b - t)) // 2 - t), text, font=font, fill=color)
    return im.resize((w, h), Image.LANCZOS)


def hexc(s):
    return tuple(int(s[i:i + 2], 16) for i in (1, 3, 5)) + (255,)


def gauge_image(frac, track, fill):
    """rounded track with a rounded fill of the given fraction (the original bar, redrawn at GAUGE_W)"""
    w, h = GAUGE_W * SS, GAUGE_H * SS
    img = Image.new("RGBA", (w, h), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    d.rounded_rectangle((0, 0, w - 1, h - 1), radius=h // 2, fill=track)
    fw = int(round(frac * w))
    if fw > 0:
        mask = Image.new("L", (w, h), 0)
        ImageDraw.Draw(mask).rounded_rectangle((0, 0, max(fw, h) - 1, h - 1), radius=h // 2, fill=255)
        img.paste(Image.new("RGBA", (w, h), fill), (0, 0), mask)
    return img.resize((GAUGE_W, GAUGE_H), Image.LANCZOS)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--art-in", required=True)
    ap.add_argument("--out", required=True)
    ap.add_argument("--font")
    a = ap.parse_args()
    ids = header_ids(HEADER)
    font_path = find_font(a.font)
    f_sur, f_next = load_font(font_path, 16), load_font(font_path, 15)
    f_unit = load_font(font_path, 10)                      # the "m" must fit one 10 px digit slot
    out = {}

    def add(offset, img):
        out[SRC_BASE + offset] = img

    with zipfile.ZipFile(a.art_in) as zi:                     # faint "POWERED BY BMW M TAXI / Cash only" logo, baked into the background
        logo = Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "assets", "taxi_logo_faint.png")).convert("RGBA")
        lw = LOGO_W
        logo = logo.resize((lw, int(round(lw * logo.height / logo.width))), Image.LANCZOS)
        for name in ("TAXI_IMG_BG_NORMAL", "TAXI_IMG_BG_SPORT"):
            bgi = Image.open(io.BytesIO(zi.read(f"{SRC_BASE + ids[name]}.png"))).convert("RGBA")
            bgi.alpha_composite(logo, (LOGO_CX - logo.width // 2, LOGO_CY - logo.height // 2))
            add(ids[name], bgi)
    with zipfile.ZipFile(a.art_in) as zi:                     # footer text: right end moved to the right end of the panel (x 986)
        for name in ("TAXI_IMG_FOOTER_NORMAL", "TAXI_IMG_FOOTER_SPORT"):
            fi = Image.open(io.BytesIO(zi.read(f"{SRC_BASE + ids[name]}.png"))).convert("RGBA")
            moved = Image.new("RGBA", fi.size, (0, 0, 0, 0))
            for y0, y1 in ((0, 31), (31, fi.height)):                   # each of the two lines ends on the right edge
                band = fi.crop((0, y0, fi.width, y1))
                box = band.split()[3].point(lambda v: 255 if v > 30 else 0).getbbox()
                if box: moved.alpha_composite(band.crop((box[0], 0, box[2], band.height)), (box[0] + (FOOTER_RIGHT - FOOTER_X) - box[2], y0))
            add(ids[name], moved)
    with zipfile.ZipFile(a.art_in) as zi:                     # colours are taken from the original bars
        for sport in (0, 1):
            gb = ids["TAXI_IMG_GAUGE_SPORT" if sport else "TAXI_IMG_GAUGE_NORMAL"]
            cols = []
            for k in (0, 20):
                px = Image.open(io.BytesIO(zi.read(f"{SRC_BASE + gb + k}.png"))).convert("RGBA")
                cols.append(px.getpixel((px.width // 2, px.height // 2)))
            for k in range(21):
                add(gb + k, gauge_image(k / 20.0, cols[0], cols[1]))
    normal_none, normal_lit, sport_c = hexc("#9ba5b4"), hexc("#fbbf24"), hexc("#fdba74")
    for sport in (0, 1):
        for tier in range(3):
            for o in range(2):
                tags = []
                if tier == 1: tags.append("야간 +20%")
                if tier == 2: tags.append("심야 +40%")
                if o: tags.append("시외 +20%")
                if sport: tags.append("sports+ +50%")
                mult = 1.0 + (0.0, 0.2, 0.4)[tier] + (0.2 if o else 0.0) + (0.5 if sport else 0.0)
                if tags:
                    text = " · ".join(tags) + f" (총 {mult:.2f}x)"
                    color = sport_c if sport else normal_lit
                else:
                    text, color = "할증 없음 (서울•경기 기본 요율 1.00x)", normal_none
                base = ids["TAXI_IMG_SURCH_SPORT" if sport else "TAXI_IMG_SURCH_NORMAL"]
                add(base + tier * 2 + o, text_image(GAUGE_W, 26, text, f_sur, color, "right"))
        nc = hexc("#ffedd5") if sport else hexc("#d6dce6")
        lb = ids["TAXI_IMG_NEXTLBL_SPORT" if sport else "TAXI_IMG_NEXTLBL_NORMAL"]
        if not sport:                                  # the base-distance phase never occurs with sports+ on
            add(lb, text_image(120, 24, "기본거리", f_next, nc, "left"))
        add(lb + 1, Image.new("RGBA", (120, 24), (0, 0, 0, 0)))      # the "next 100 won" readout is no longer shown
        db = ids["TAXI_IMG_NEXTDIG_SPORT" if sport else "TAXI_IMG_NEXTDIG_NORMAL"]
        for d in range(10):
            add(db + d, text_image(NEXT_W, 24, str(d), f_next, nc, "center"))
        add(db + 10, Image.new("RGBA", (NEXT_W, 24), (0, 0, 0, 0)))
        add(db + 11, text_image(NEXT_W, 24, "m", f_unit, nc, "center"))
        add(ids["TAXI_IMG_NEXTUNIT_SPORT" if sport else "TAXI_IMG_NEXTUNIT_NORMAL"], text_image(NEXT_W, 24, "m", f_unit, nc, "center"))
        if not sport:
            add(ids["TAXI_IMG_NEXTUNIT_BLANK"], Image.new("RGBA", (NEXT_W, 24), (0, 0, 0, 0)))

    with zipfile.ZipFile(a.art_in) as zi, zipfile.ZipFile(a.out, "w", zipfile.ZIP_DEFLATED) as zo:
        for it in zi.infolist():
            num = re.fullmatch(r"(\d+)\.png", it.filename)
            if num and int(num.group(1)) in out:
                continue                                # regenerated below
            zo.writestr(it, zi.read(it.filename))
        for num, img in sorted(out.items()):
            b = io.BytesIO(); img.save(b, "PNG")
            zo.writestr(f"{num}.png", b.getvalue())
    print(f"added {len(out)} text images -> {a.out}")


main()
