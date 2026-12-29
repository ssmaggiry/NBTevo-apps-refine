#!/usr/bin/env python3
"""The picture the car's menu shows as the preview of the app (the owner, 2026-12-27): the unicorn and the logo of the meter, drawn as
one transparent picture; the plugin keeps the meter's own pictures blank until the page is opened (TAXI_MODEL_COVER). Writes it into
native/manifests/TaxiMeter_ALL_Images.zip and adds its model and component to TaxiMeter.xml: run it again after wide_layout.py.

On the car the preview shows about the page's x -80..394, its middle is x 167, y 238 (measured on the owner's photo of the MHD app,
2026-12-27; IDEmu shows it 79 px further right). A page draws nothing left of its x 0, so an opaque picture would show its border.

  python3 tools/make_cover.py [picture.png: also saved there]
"""
import io
import os
import re
import sys
import zipfile
import numpy as np
from PIL import Image, ImageFilter

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
ART = os.path.join(ROOT, "native", "manifests", "TaxiMeter_ALL_Images.zip")
XML = os.path.join(ROOT, "native", "manifests", "TaxiMeter.xml")
IMAGE, MODEL, COMPONENT = 60580, 112, 249
X, Y, W, H = 0, 11, 334, 454
MIDDLE = 167 - X
FRAME, UNICORN_W, UNICORN_Y = 16, 312, 42       # the frame of the GIF with the wings up
LOGO_W, LOGO_Y = 200, 280


def unicorn():
    """Light on black: added to the background. The crop leaves out the watermark."""
    gif = Image.open(os.path.join(ROOT, "art", "sprites", "unicorn_sport.gif"))
    gif.seek(FRAME)
    glow = np.clip(np.asarray(gif.convert("RGB").crop((85, 2, 520, 318))).astype(np.float32) - 45, 0, None) * 255 / 210
    pic = Image.fromarray(np.clip(glow, 0, 255).astype(np.uint8))
    return pic.resize((UNICORN_W, round(UNICORN_W * pic.height / pic.width)), Image.LANCZOS)


def logo():
    """The faint logo behind the fare, in its full colours."""
    faint = Image.open(os.path.join(ROOT, "tools", "assets", "taxi_logo_faint.png")).convert("RGBA")
    px = np.asarray(faint).astype(np.float32).copy()
    alpha = px[..., 3]
    px[..., 3] = np.clip(alpha * 255 / np.percentile(alpha[alpha > 8], 80), 0, 255)
    px[..., :3] = np.clip(px[..., :3] * 1.15, 0, 255)
    pic = Image.fromarray(px.astype(np.uint8), "RGBA").crop(faint.getbbox())
    return pic.resize((LOGO_W, round(LOGO_W * pic.height / pic.width)), Image.LANCZOS)


def cover():
    """Light is added to whatever the car draws behind: its brightest channel is the alpha."""
    yy, xx = np.mgrid[0:H, 0:W]
    glow = np.clip(1 - np.hypot((xx - MIDDLE) / 165, (yy - 195) / 170), 0, 1)[..., None] ** 1.6
    light = glow * np.array([62, 30, 6])
    animal = unicorn()
    x = MIDDLE - UNICORN_W // 2 + 13          # what is seen of it is left of its middle
    halo = Image.new("RGB", (W, H))
    halo.paste(animal, (x, UNICORN_Y))
    light += np.asarray(halo.filter(ImageFilter.GaussianBlur(9))) * .55 + np.asarray(halo)
    light = np.clip(light, 0, 255) * np.clip(np.minimum(xx, W - 1 - xx) / 10, 0, 1)[..., None]    # nothing at the border
    alpha = light.max(axis=2)
    colour = light * 255 / np.maximum(alpha, 1)[..., None]
    page = Image.fromarray(np.dstack([colour, alpha]).round().astype(np.uint8), "RGBA")
    page.alpha_composite(logo(), (MIDDLE - LOGO_W // 2, LOGO_Y))
    # Coarser colours where they are faint, or the archive passes its limit (256 colours show rings in the glow).
    px = np.asarray(page).astype(int)
    a = px[..., 3:]
    step = np.where(a < 24, 64, np.where(a < 96, 16, 4))
    px = np.dstack([np.where(a > 0, np.minimum(px[..., :3] // step * step + step // 2, 255), 0), a]).astype(np.uint8)
    assert not px[0, :, 3].any() and not px[-1, :, 3].any() and not px[:, 0, 3].any() and not px[:, -1, 3].any()   # no border to be seen
    page = Image.fromarray(px, "RGBA")
    left, top, right, bottom = page.getchannel("A").point(lambda v: 255 if v > 30 else 0).getbbox()
    assert abs((left + right) / 2 - MIDDLE) < 3 and abs(Y + (top + bottom) / 2 - 238) < 5, (left, top, right, bottom)
    return page


def write(page):
    data = io.BytesIO()
    page.save(data, "PNG", optimize=True)
    with zipfile.ZipFile(ART) as old:
        files = [(i, old.read(i)) for i in old.infolist() if i.filename != "%d.png" % IMAGE]
    with zipfile.ZipFile(ART, "w", zipfile.ZIP_DEFLATED) as new:
        for info, body in files:
            new.writestr(info, body, info.compress_type)
        new.writestr(zipfile.ZipInfo("%d.png" % IMAGE), data.getvalue(), zipfile.ZIP_DEFLATED)
    xml = open(XML, encoding="utf-8").read()
    xml = re.sub(r'\n          <image id="%d".*?</image>' % COMPONENT, "", xml, flags=re.S)
    if '<imageIdModel id="%d"' % MODEL not in xml:
        first = re.search(r'\n( *)<raBoolModel ', xml)
        xml = xml[:first.start()] + '\n%s<imageIdModel id="%d" imageId="%d" />' % (first.group(1), MODEL, IMAGE) + xml[first.start():]
    last = re.search(r'\n          <button id="300"', xml).start()      # over every picture, under the buttons (they have none)
    rows = "".join('\n              <property id="%d" value="%s" />' % p for p in
                   ((20, X), (21, Y), (9, W), (10, H), (2, "false"), (3, "true")))
    xml = xml[:last] + '\n          <image id="%d" model="%d">\n            <properties>%s\n            </properties>\n          </image>' % (
        COMPONENT, MODEL, rows) + xml[last:]
    with open(XML, "w", encoding="utf-8") as f:
        f.write(xml)


if __name__ == "__main__":
    picture = cover()
    write(picture)
    if len(sys.argv) > 1:
        picture.save(sys.argv[1])
    print("%s: %d bytes (at most 1024000)" % (os.path.basename(ART), os.path.getsize(ART)))
