"""Draws the rows of the settings page (images 56431..56437) and the main screen's logging-mode line (56438), and puts them into the
image zip. They are pictures because the car shows Korean sent at run time as garbage and gives checkbox text no colour. The rows lie
under blank buttons, like the map tiles; the backgrounds are clear so that the cursor's bar shows.
python3 tools/make_setting.py     (needs Noto Sans CJK: apt install fonts-noto-cjk)"""
import io
import zipfile
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parent.parent
FONT = "/usr/share/fonts/opentype/noto/NotoSansCJK-%s.ttc"
ORANGE, WHITE, BOX, S = (255, 140, 40, 255), (222, 226, 228, 255), (165, 180, 200, 255), 4
ROW_W, ROW_H, PITCH = 900, 66, 75


def font(size, weight="Regular"):
    return ImageFont.truetype(FONT % weight, size * S, index=1)   # 1: the Korean face


def canvas(w, h, colour):   # clear, but in the text's own colour, so that no dark edge comes from the scaling
    im = Image.new("RGBA", (w * S, h * S), colour[:3] + (0,))
    return im, ImageDraw.Draw(im)


def row(text, colour, ticked):
    im, d = canvas(ROW_W, ROW_H, colour)
    d.rectangle([11 * S, 20 * S, 36 * S, 45 * S], outline=BOX, width=2 * S)
    if ticked:
        d.line([(16 * S, 32 * S), (22 * S, 39 * S), (32 * S, 24 * S)], fill=(255, 255, 255, 255), width=4 * S, joint="curve")
    d.text((53 * S, 33 * S), text, font=font(28), fill=colour, anchor="lm")
    return im


def guide():   # rows four and five in one picture
    im, d = canvas(ROW_W, PITCH + ROW_H, ORANGE)
    d.text((11 * S, 33 * S), "로깅 모드 켜짐", font=font(28), fill=ORANGE, anchor="lm")
    d.text((11 * S, (PITCH + 33) * S), "로그 기록이 끝나면 체크 해제 후 차를 잠가 15분 이상 재워 주세요", font=font(28), fill=ORANGE, anchor="lm")
    return im


def line():    # the size and place of the notice 56401
    im, d = canvas(1040, 28, ORANGE)
    text, f = "MHD Map Logging Mode 켜짐. 맵·배기·쿨링 버튼은 동작하지 않습니다.", font(15, "Bold")
    half = d.textlength(text, font=f) / 2 + 20 * S
    d.rounded_rectangle([520 * S - half, S, 520 * S + half, 27 * S], radius=13 * S, fill=(31, 17, 5, 255), outline=ORANGE, width=2 * S)
    d.text((520 * S, 14 * S), text, font=f, fill=ORANGE, anchor="mm")
    return im


def main():
    pictures = {}
    for number, text, colour in ((56431, "MHD Map Logging Mode", ORANGE), (56433, "로그를 USB에 복사", WHITE),
                                 (56435, "USB에서 업데이트 설치", WHITE)):
        pictures[number], pictures[number + 1] = row(text, colour, False), row(text, colour, True)
    pictures[56437], pictures[56438] = guide(), line()
    new = {}
    for number, im in pictures.items():
        out = io.BytesIO()
        im.resize((im.width // S, im.height // S), Image.LANCZOS).save(out, "PNG", optimize=True)
        new["%d.png" % number] = out.getvalue()
        (ROOT / "images" / ("%d.png" % number)).write_bytes(out.getvalue())
    path = ROOT / "plugin/MhdMaps_ALL_Images.zip"
    with zipfile.ZipFile(path) as z:
        old = [(i, z.read(i)) for i in z.infolist() if i.filename not in new]
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED) as z:
        for info, data in old:
            z.writestr(info, data)
        for name, data in new.items():
            info = zipfile.ZipInfo(name, (2026, 1, 1, 0, 0, 0))
            info.compress_type, info.external_attr = zipfile.ZIP_DEFLATED, 0o644 << 16
            z.writestr(info, data)


if __name__ == "__main__":
    main()
