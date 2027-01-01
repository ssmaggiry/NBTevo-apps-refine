"""v1.4.1 "wide" layout: the panel fills the plug-in area of the NBT Evo screen (1259 x 477 app pixels, measured in IDEmu:
app (0,0) is screen (181,63)) with 16 px side margins, and every word is redrawn at TEXT_PX (21 px; was 13-16).

Positions follow the original 1024 x 460 design, stretched to the panel (KX, KY); pictures keep one scale (S), so the
horse, the digits and the buttons' frames are not distorted. Frames (background, buttons) are rebuilt from their edge
slices, so corners stay sharp at the new width. Image ids are unchanged: the same libTaxiMeter.so drives this layout.

    placed, images = wide(h, comps, zin, shift, need)
placed: [(name, model, X, Y, W, H)] in app pixels; images: {image id: RGBA image of exactly its slot's size}.
"""
import io, os
from PIL import Image, ImageDraw, ImageFont

AREA = (1259, 477, 0, 0)                 # W, H, X, Y of the plug-in area in app pixels
PANEL = (16, 11, 1243, 465)              # x0, y0, x1, y1
TEXT_PX = 21
S = 0.97                                 # picture scale against the original design (it was 0.913)
SS = 4                                   # text supersampling
HERE = os.path.dirname(os.path.abspath(__file__))
FONT_CANDS = ["/usr/share/fonts/opentype/noto/NotoSansCJK-Bold.ttc", "C:/Windows/Fonts/malgunbd.ttf",
              "/System/Library/Fonts/AppleSDGothicNeo.ttc"]

KX = (PANEL[2] - PANEL[0]) / 1024.0
KY = (PANEL[3] - PANEL[1]) / 460.0


def X(x): return PANEL[0] + x * KX
def Y(y): return PANEL[1] + y * KY
def sz(v): return max(1, round(v * S))


_fonts = {}
def font(px):
    key = round(px * SS)
    if key not in _fonts:
        path = next(p for p in FONT_CANDS if os.path.exists(p))
        f = None
        if path.endswith(".ttc"):
            for i in range(8):
                try:
                    c = ImageFont.truetype(path, key, index=i)
                except OSError:
                    break
                if "KR" in " ".join(c.getname()):
                    f = c; break
        _fonts[key] = f or ImageFont.truetype(path, key)
    return _fonts[key]


def text_size(parts, px):
    d = ImageDraw.Draw(Image.new("RGBA", (1, 1)))
    w = 0
    for t, _, s in parts:
        l, _, r, _ = d.textbbox((0, 0), t, font=font(px * s)); w += r - l
    return w // SS + 1


def text_image(w, h, parts, px, align, italic=False):
    """parts: (text, rgba, relative size). Drawn supersampled, vertically centred on the Hangul body."""
    W, H = w * SS, h * SS
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    f = font(px)
    _, t, _, b = d.textbbox((0, 0), "가", font=f)
    mid = (t + b) / 2
    widths = []
    for txt, _, s in parts:
        l, _, r, _ = d.textbbox((0, 0), txt, font=font(px * s)); widths.append(r - l)
    tw = sum(widths)
    pad = 3 * SS
    x = {"left": pad, "right": W - tw - pad, "center": (W - tw) // 2}[align]
    if w * SS < tw + 2 * pad:                              # a tight slot: centre on the glyph, no side padding
        pad = 0; x = (W - tw) // 2
    for (txt, col, s), wd in zip(parts, widths):
        ff = font(px * s)
        l, _, _, _ = d.textbbox((0, 0), txt, font=ff)
        y = H / 2 - mid - (0 if s == 1 else px * SS * 0.35)
        d.text((x - l, y), txt, font=ff, fill=col)
        x += wd
    if italic:
        im = im.transform(im.size, Image.AFFINE, (1, 0.22, -0.11 * H, 0, 1, 0), Image.BICUBIC)
    return im.resize((w, h), Image.LANCZOS)


def bright_color(im, box=None, top=40):
    """the text colour of an art image: mean of its brightest opaque pixels"""
    px = [p for p in (im.crop(box) if box else im).getdata() if p[3] > 200]
    px.sort(key=lambda p: p[0] + p[1] + p[2], reverse=True)
    sel = px[:top] or [(255, 255, 255, 255)]
    return tuple(sum(p[i] for p in sel) // len(sel) for i in range(3)) + (255,)


def hslice(im, new_w, cap, col):
    """stretch an image horizontally: keep `cap` px at each end, repeat column `col` in between"""
    w, h = im.size
    out = Image.new("RGBA", (new_w, h), (0, 0, 0, 0))
    out.paste(im.crop((0, 0, cap, h)), (0, 0))
    out.paste(im.crop((w - cap, 0, w, h)), (new_w - cap, 0))
    strip = im.crop((col, 0, col + 1, h))
    for x in range(cap, new_w - cap):
        out.paste(strip, (x, 0))
    return out


DISCOUNT = (255, 150, 175, 255)          # v1.9.0: 할인, the button's word and its part of the text line


def recolour(im, hue):
    """the same picture in another hue: the discount button is the green one in rose"""
    r, g, b, a = im.split()
    h, s, v = Image.merge("RGB", (r, g, b)).convert("HSV").split()
    out = Image.merge("HSV", (h.point(lambda _: round(hue * 255)), s, v.point(lambda x: min(255, round(x * 1.15))))).convert("RGB")
    out.putalpha(a)
    return out


def ride_art(src, x0, x1, letters):
    """The original ride buttons say "운행 종료" (red) and "주행 시작" (green); the car shows "운행 중지" (the fare can go
    on from there) and "운행 시작". Only the changed letters, between x0 and x1 of the 440 x 62 original, are redrawn:
    letters = (x, letter), in the size and on the line of the original words."""
    im = src.copy()
    im.paste(im.crop((120, 0, 121, im.height)).resize((x1 - x0, im.height)), (x0, 0))   # the button only shades top to bottom
    big = Image.new("RGBA", (im.width * SS, im.height * SS), (255, 255, 255, 0))
    d = ImageDraw.Draw(big)
    for x, ch in letters:
        d.text((x * SS, 39 * SS), ch, font=font(27), fill=(255, 255, 255, 255), anchor="ls")
    im.alpha_composite(big.resize(im.size, Image.LANCZOS))
    return im


def reset_button(size, enabled, px):
    """v1.8.0 요금 리셋, v1.9.0 리셋 후 시작: a pill like the ride button, slate grey; dimmed while a ride runs (the button does nothing then)"""
    w, hh = size
    W, H = w * SS, hh * SS
    top, bottom, edge, text = ((0x5b, 0x65, 0x76), (0x37, 0x41, 0x51), (0x9c, 0xa3, 0xaf), (255, 255, 255)) if enabled else \
                              ((0x2b, 0x30, 0x3a), (0x22, 0x26, 0x2e), (0x3f, 0x46, 0x52), (0x6b, 0x72, 0x80))
    grad = Image.new("RGBA", (W, H))
    gd = ImageDraw.Draw(grad)
    for y in range(H):
        t = y / max(1, H - 1)
        gd.line([(0, y), (W, y)], fill=tuple(round(a + (b - a) * t) for a, b in zip(top, bottom)) + (255,))
    mask = Image.new("L", (W, H), 0)
    inset = 2 * SS
    ImageDraw.Draw(mask).rounded_rectangle([inset, inset, W - 1 - inset, H - 1 - inset], radius=(H - 2 * inset) // 2, fill=255)
    im = Image.new("RGBA", (W, H), (0, 0, 0, 0))
    im.paste(grad, (0, 0), mask)
    ImageDraw.Draw(im).rounded_rectangle([inset, inset, W - 1 - inset, H - 1 - inset], radius=(H - 2 * inset) // 2,
                                         outline=edge + (255,), width=SS * 2)
    im = im.resize((w, hh), Image.LANCZOS)
    im.alpha_composite(text_image(w, hh, [("리셋 후 시작", text + (255,), 1)], px, "center"))
    return im


NOTICE_LINES = [[("면허 없이 유상으로 승객을 운송한 자는", 0)],
                [("“여객자동차 운수사업법 제90조 1호, 8호”에 따라", 0)],
                [("2년 이하의 징역", 1), (" 또는 ", 0), ("2천만 원 이하의 벌금", 1), ("에", 0)],
                [("처해질 수 있습니다.", 0)]]
NOTICE_END = "철컹철컹…"


def notice_page(size):
    """v1.8.1 유상 운송 금지 안내: the page's text as one clear picture (the car reads Korean sent at run time as Latin-1).
    The owner's wording and layout (2026-12-22); the page's title is the state's own text."""
    w, hh = size
    bold = next(p for p in FONT_CANDS if os.path.exists(p))
    regular = bold.replace("Bold", "Regular")
    if not os.path.exists(regular):
        regular = bold
    def kr(path, px):
        if path.endswith(".ttc"):
            for i in range(8):
                try:
                    f = ImageFont.truetype(path, px * SS, index=i)
                except OSError:
                    break
                if "KR" in " ".join(f.getname()):
                    return f
        return ImageFont.truetype(path, px * SS)
    fonts = [kr(regular, 38), kr(bold, 38)]
    cols = [(238, 238, 238, 255), (255, 180, 60, 255)]
    im = Image.new("RGBA", (w * SS, hh * SS), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    for n, parts in enumerate(NOTICE_LINES):
        x = 28 * SS
        for text, hot in parts:
            d.text((x, (76 + 66 * n) * SS), text, font=fonts[hot], fill=cols[hot], anchor="ls")
            x += d.textlength(text, font=fonts[hot])
        if x > (w - 16) * SS:
            raise SystemExit("notice page: a line is too wide")
    d.text(((w - 28) * SS, (hh - 28) * SS), NOTICE_END, font=fonts[1], fill=cols[1], anchor="rs")
    return im.resize((w, hh), Image.LANCZOS)


def wide(h, comps, zin, shift, need):
    art = lambda iid: Image.open(io.BytesIO(zin.read(f"{iid - shift}.png"))).convert("RGBA")
    base = h["TAXI_IMG_BASE"]
    import re
    hdr = open(os.path.join(HERE, "..", "native", "src", "common", "taxi_meter.h"), encoding="utf-8").read()
    ids = {n: base + int(v) for n, v in re.findall(r"\b(TAXI_IMG_\w+)\s*=\s*TAXI_IMG_BASE\s*\+\s*(\d+)", hdr)}
    by = {c[0]: c for c in comps}
    placed, images = {}, {}

    def place(name, x, y, w, hh):
        placed[name] = (name, by[name][1], round(x), round(y), round(w), round(hh))

    def scaled(iid):
        im = art(iid)
        if iid == ids["TAXI_IMG_BTN_RIDE_STOP"]:
            im = ride_art(im, 230, 300, ((237.9, "중"), (265.3, "지")))
        elif iid == ids["TAXI_IMG_BTN_RIDE_START"]:
            im = ride_art(im, 165, 200, ((174.25, "운"),))
        return im.resize((sz(im.size[0]), sz(im.size[1])), Image.LANCZOS)

    R = X(986)                                            # right edge of the fare, the gauge and the texts under it

    # background: frame rebuilt at the panel size (corners kept), logo centred in the display box
    pw, ph = PANEL[2] - PANEL[0], PANEL[3] - PANEL[1]
    logo = Image.open(os.path.join(HERE, "assets", "taxi_logo_faint.png")).convert("RGBA")
    logo = logo.resize((225, round(225 * logo.height / logo.width)), Image.LANCZOS)
    for name in ("TAXI_IMG_BG_NORMAL", "TAXI_IMG_BG_SPORT"):
        src = art(ids[name])                              # 1024 x 460, with the old logo at x 300..530
        rows = Image.new("RGBA", (1024, ph), (0, 0, 0, 0))     # drop rows 300.. below the display box (flat there)
        cut = 460 - ph
        rows.paste(src.crop((0, 0, 1024, 300)), (0, 0)); rows.paste(src.crop((0, 300 + cut, 1024, 460)), (0, 300))
        left, right = rows.crop((0, 0, 280, ph)), rows.crop((560, 0, 1024, ph))
        bg = Image.new("RGBA", (pw, ph), (0, 0, 0, 0))
        bg.paste(left, (0, 0)); bg.paste(right, (pw - right.width, 0))
        strip = rows.crop((280, 0, 281, ph))
        for x in range(280, pw - right.width):
            bg.paste(strip, (x, 0))
        bg.alpha_composite(logo, (pw // 2 - logo.width // 2, (66 + 294) // 2 - logo.height // 2))
        images[ids[name]] = bg
    place("BG", PANEL[0], PANEL[1], pw, ph)

    # surcharge buttons: frame stretched to the new width, word redrawn
    words = {"LATE": "심야", "OUT": "시외", "SPORT": "sports", "DISCOUNT": "할인"}
    for key, word in words.items():
        _, _, x, y, w, hh = by["BTN_" + key]
        bw, bh = round(w * KX), sz(hh)
        for state in ("OFF", "ON"):
            src = art(ids[f"TAXI_IMG_BTN_{key}_{state}"]) if key != "DISCOUNT" else \
                art(ids["TAXI_IMG_BTN_LATE_OFF"]) if state == "OFF" else recolour(art(ids["TAXI_IMG_BTN_OUT_ON"]), 0.95)
            frame = hslice(src, bw, 16, 12).resize((bw, bh), Image.LANCZOS)
            col = bright_color(src, (40, 6, src.width - 40, src.height - 6))
            if key == "DISCOUNT" and state == "ON":
                col = DISCOUNT
            if key == "SPORT":
                plus = bright_color(src, (src.width // 2 + 20, 4, src.width // 2 + 45, 20), top=12)
                parts = [("sports", col, 1), ("+", plus, 0.7)]
            else:
                parts = [(word, col, 1)]
            frame.alpha_composite(text_image(bw, bh, parts, TEXT_PX, "center", italic=(key == "SPORT")))
            images[ids[f"TAXI_IMG_BTN_{key}_{state}"]] = frame
            if key == "DISCOUNT" and state == "OFF":           # v1.9.1: it does nothing during a ride
                dim = frame.copy()
                dim.putalpha(frame.getchannel("A").point(lambda v: round(v * .42)))
                images[ids["TAXI_IMG_BTN_DISCOUNT_DIM"]] = dim
        place("BTN_" + key, X(x), Y(y), bw, bh)

    # pictures at one scale
    for name, img_ids in (("SPRITE", [i for i in need if base + 400 <= i < base + 500]),
                          ("BTN_RIDE", [ids["TAXI_IMG_BTN_RIDE_STOP"], ids["TAXI_IMG_BTN_RIDE_START"]])):
        _, _, x, y, w, hh = by[name]
        for i in img_ids: images[i] = scaled(i)
        place(name, X(x), Y(y), sz(w), sz(hh))
    # v1.8.0 요금 리셋: right of the ride button, same height, in the free space left of the footer text
    _, _, rx, ry, rw, rh = placed["BTN_RIDE"]
    reset_w = 170
    for iid, enabled in ((ids["TAXI_IMG_BTN_RESET"], True), (ids["TAXI_IMG_BTN_RESET_DIM"], False)):
        images[iid] = reset_button((reset_w, rh), enabled, round(TEXT_PX * 1.1))
    place("BTN_RESET", rx + rw + 16, ry, reset_w, rh)
    _, _, x, y, w, hh = by["GAUGE"]
    for i in [i for i in need if base + 300 <= i < base + 400]: images[i] = scaled(i)
    place("GAUGE", R - sz(w), Y(y), sz(w), sz(hh))

    # fare digits and the won sign: right-anchored group, one scale
    _, _, xw, yw, ww, hw = by["LBL_WON"]
    for i in (ids["TAXI_IMG_LBL_WON_NORMAL"], ids["TAXI_IMG_LBL_WON_SPORT"]): images[i] = scaled(i)
    place("LBL_WON", R - sz(ww), Y(yw), sz(ww), sz(hw))
    for i in [i for i in need if base + 100 <= i < base + 140]: images[i] = scaled(i)
    for k in range(6):
        _, _, x, y, w, hh = by[f"FARE{k}"]
        place(f"FARE{k}", R - sz(986 - x), Y(y), sz(w), sz(hh))

    # small digit rows (one scale) with their labels redrawn above
    for i in [i for i in need if base + 200 <= i < base + 240]: images[i] = scaled(i)
    rows = {"DIST": ["DIST_HI"] + [f"DIST{k}" for k in range(5)], "DRIVE": [f"DRIVE{k}" for k in range(8)],
            "LOW": [f"LOW{k}" for k in range(8)]}
    labels = {"DIST": ("LBL_DIST", "주행 거리 km", "left"), "DRIVE": ("LBL_DRIVE", "주행 시간", "center"),
              "LOW": ("LBL_LOW", "저속 시간", "right")}
    for key, names in rows.items():
        cs = [by[n] for n in names]
        left, right = cs[0][2], cs[-1][2] + cs[-1][4]
        width = sz(right - left)
        lbl, text, align = labels[key]
        gx = {"left": X(left), "center": X((left + right) / 2) - width / 2, "right": R - width}[align]
        for n, (_, _, x, y, w, hh) in zip(names, cs):
            place(n, gx + sz(x - left), Y(y) + 4, sz(w), sz(hh))
        src = art(ids["TAXI_IMG_" + lbl])
        col = bright_color(src)
        lw, lh = text_size([(text, col, 1)], TEXT_PX) + 8, 30
        images[ids["TAXI_IMG_" + lbl]] = text_image(lw, lh, [(text, col, 1)], TEXT_PX, "center")
        place(lbl, gx + width / 2 - lw / 2, Y(330) - TEXT_PX * 0.55 - lh / 2, lw, lh)

    # footer: two lines, right edge on R, colours of the original lines
    fw = 0
    for name in ("TAXI_IMG_FOOTER_NORMAL", "TAXI_IMG_FOOTER_SPORT"):
        src = art(ids[name])
        c1, c2 = bright_color(src, (0, 0, src.width, 31)), bright_color(src, (0, 31, src.width, src.height))
        l1, l2 = "기본 4,800원 (1.6 km)", "심야 22~04시 최대 40% · 시계외 20% · sports+ 50%"
        fw = max(text_size([(l1, c1, 1)], TEXT_PX), text_size([(l2, c2, 1)], TEXT_PX)) + 10
        line = round(TEXT_PX * 1.3)
        im = Image.new("RGBA", (fw, 2 * line), (0, 0, 0, 0))
        im.alpha_composite(text_image(fw, line, [(l1, c1, 1)], TEXT_PX, "right"), (0, 0))
        im.alpha_composite(text_image(fw, line, [(l2, c2, 1)], TEXT_PX, "right"), (0, line))
        images[ids[name]] = im
    place("FOOTER", R - fw, Y(413) + 4 - line, fw, 2 * line)
    if placed["BTN_RESET"][2] + placed["BTN_RESET"][4] + 12 > placed["FOOTER"][2]:
        raise SystemExit("the reset button runs into the footer text")

    # surcharge line under the gauge: 12 strings, and the same with the discount (v1.9.0)
    hexc = lambda s: tuple(int(s[i:i + 2], 16) for i in (1, 3, 5)) + (255,)
    normal_none, normal_lit, sport_c = hexc("#9ba5b4"), hexc("#fbbf24"), hexc("#fdba74")
    texts = {}
    for sport in (0, 1):
        for tier in range(3):
            for o in range(2):
                tags = (["심야 +20%"] if tier == 1 else []) + (["심야 +40%"] if tier == 2 else []) + \
                       (["시외 +20%"] if o else []) + (["sports+ +50%"] if sport else [])
                mult = 1.0 + (0.0, 0.2, 0.4)[tier] + (0.2 if o else 0.0) + (0.5 if sport else 0.0)
                if tags:
                    t, c = " · ".join(tags) + f" (총 {mult:.2f}x)", (sport_c if sport else normal_lit)
                else:
                    t, c = "할증 없음 (서울•경기 기본 요율 1.00x)", normal_none
                texts[ids["TAXI_IMG_SURCH_SPORT" if sport else "TAXI_IMG_SURCH_NORMAL"] + tier * 2 + o] = [(t, c, 1)]
                texts[ids["TAXI_IMG_SURCH_DISC_SPORT" if sport else "TAXI_IMG_SURCH_DISC_NORMAL"] + tier * 2 + o] = \
                    ([(" · ".join(tags) + " · ", c, 1)] if tags else []) + [("할인 -50%", DISCOUNT, 1)]
    sw = max(text_size(parts, TEXT_PX) for parts in texts.values()) + 10
    for i, parts in texts.items():
        images[i] = text_image(sw, 30, parts, TEXT_PX, "right")
    place("SURCH", R - sw, Y(275) + 4 - 15, sw, 30)

    # base distance readout under the horse: label, four digits, unit
    unit_px = TEXT_PX * 0.75
    dw = max(text_size([(str(d), (0, 0, 0, 255), 1)], TEXT_PX) for d in range(10)) - 1   # as tight as typeset digits
    dw = max(dw, text_size([("m", (0, 0, 0, 255), 1)], unit_px))
    lw = text_size([("기본거리", (0, 0, 0, 255), 1)], TEXT_PX) + 10
    total = lw + 4 * dw + dw
    lx = X(184) - total / 2
    cy = Y(278) + 2
    for sport in (0, 1):
        nc = hexc("#ffedd5") if sport else hexc("#d6dce6")
        lb = ids["TAXI_IMG_NEXTLBL_SPORT" if sport else "TAXI_IMG_NEXTLBL_NORMAL"]
        if not sport:
            images[lb] = text_image(lw, 30, [("기본거리", nc, 1)], TEXT_PX, "left")
        images[lb + 1] = Image.new("RGBA", (lw, 30), (0, 0, 0, 0))
        db = ids["TAXI_IMG_NEXTDIG_SPORT" if sport else "TAXI_IMG_NEXTDIG_NORMAL"]
        for d in range(10):
            images[db + d] = text_image(dw, 30, [(str(d), nc, 1)], TEXT_PX, "center")
        images[db + 10] = Image.new("RGBA", (dw, 30), (0, 0, 0, 0))
        images[db + 11] = text_image(dw, 30, [("m", nc, 1)], unit_px, "center")
        images[ids["TAXI_IMG_NEXTUNIT_SPORT" if sport else "TAXI_IMG_NEXTUNIT_NORMAL"]] = \
            text_image(dw, 30, [("m", nc, 1)], unit_px, "center")
    images[ids["TAXI_IMG_NEXTUNIT_BLANK"]] = Image.new("RGBA", (dw, 30), (0, 0, 0, 0))
    place("NEXT_LBL", lx, cy - 15, lw, 30)
    for k in range(4):
        place(f"NEXT_DIG{k}", lx + lw + k * dw, cy - 15, dw, 30)
    place("NEXT_UNIT", lx + lw + 4 * dw, cy - 15, dw, 30)

    missing = [c[0] for c in comps if c[0] not in placed]
    if missing:
        raise SystemExit(f"wide layout does not place: {missing}")
    return [placed[c[0]] for c in comps], {i: im for i, im in images.items() if i in need}
