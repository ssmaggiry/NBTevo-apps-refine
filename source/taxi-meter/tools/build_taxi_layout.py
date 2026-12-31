#!/usr/bin/env python3
"""Generate the TaxiMeter RHMI resources (TaxiMeter.xml, TaxiMeter.manifest, TaxiMeter_ALL_Images.zip, SHA256SUMS)
and preview pictures from the original 1024x460 art archive.

  python3 build_taxi_layout.py --art TaxiMeter_ALL_Images.orig.zip --sim native/build/taxi_sim --out deploy/TaxiMeter
         [--area W H X Y] [--with-options] [--connector 150] [--weight 230]

--area   usable screen rectangle (width, height, x, y). Default 1104 420 52 10 is the LaunchDeck rectangle.
         The 1024x460 design is scaled uniformly to fit and centred in it.
All image ids, model ids and action ids come from native/src/common/taxi_meter.h and the core itself, so the XML
cannot drift from the code. The art archive is named by 58000+ numbers; the database ids are shifted by
TAXI_IMG_BASE - 58000 (see taxi_meter.h).
"""
import argparse, hashlib, io, os, re, subprocess, sys, zipfile
import xml.etree.ElementTree as ET
from xml.sax.saxutils import quoteattr
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
HEADER = os.path.join(HERE, "..", "native", "src", "common", "taxi_meter.h")
SRC_W, SRC_H, SRC_BASE = 1024, 460, 58000
IMAGES_MAX_BYTES = 1000000   # HmiMain3D refuses more than 1,024,000
MIN_IMAGE_SIDE = 54          # HmiMain3D enlarges images smaller than this on both sides


def parse_header(path):
    text = open(path, encoding="utf-8").read()
    vals = {}
    for name, num in re.findall(r"\b(TAXI_(?:MODEL|ACT|IMG_BASE|BOOL|TEXT|STATE)\w*)\s*=\s*(\d+)", text):
        if name in vals:
            sys.exit(f"duplicate id name in header: {name}")
        vals[name] = int(num)
    return vals


def components(h):
    """(name, model id, x, y, w, h) in the original 1024x460 design."""
    M = lambda n: h["TAXI_MODEL_" + n]
    out = [("BG", M("BG"), 0, 0, 1024, 460),
           ("BTN_LATE", M("BTN_LATE"), 24, 16, 230, 38), ("BTN_OUT", M("BTN_OUT"), 272, 16, 230, 38),
           ("BTN_SPORT", M("BTN_SPORT"), 520, 16, 230, 38), ("BTN_DISCOUNT", M("BTN_DISCOUNT"), 768, 16, 230, 38),   # v1.9.0: 야간 gone
           ("BTN_RIDE", M("BTN_RIDE"), 24, 382, 440, 62), ("FOOTER", M("FOOTER"), 480, 382, 520, 62),
           ("LBL_WON", M("LBL_WON"), 930, 148, 56, 40),
           ("LBL_DIST", M("LBL_DIST"), 92, 306, 140, 26), ("LBL_DRIVE", M("LBL_DRIVE"), 452, 306, 120, 26),
           ("LBL_LOW", M("LBL_LOW"), 828, 306, 120, 26),
           ("GAUGE", M("GAUGE"), 612, 238, 374, 14), ("SPRITE", M("SPRITE"), 48, 86, 276, 176)]
    out += [("SURCH", M("SURCH"), 612, 262, 374, 26),
            ("NEXT_LBL", M("NEXT_LBL"), 122, 266, 120, 24), ("NEXT_UNIT", M("NEXT_UNIT"), 228, 266, 10, 24)]   # the gap between label and number sits at the middle of the horse (x 184)
    for i in range(4):
        out.append((f"NEXT_DIG{i}", M("NEXT_DIG0") + i, 188 + 10 * i, 266, 10, 24))
    fx = [535 + 65 * i for i in range(6)]              # six digits of the original 65 x 108, ending just left of the won sign
    for i in range(6):
        model = h["TAXI_MODEL_FARE_HI0"] if i == 0 else M("FARE0") + (i - 1)
        out.append((f"FARE{i}", model, fx[i], 102, 65, 108))
    out.append(("DIST_HI", h["TAXI_MODEL_DIST_HI"], 52, 336, 22, 36))   # hundreds; the other five slide right by one digit
    for i, x in enumerate([77, 102, 127, 139, 164]):
        out.append((f"DIST{i}", M("DIST0") + i, x, 336, 9 if i == 2 else 22, 36))
    # h:mm:ss clocks: eight slots (hh : mm : ss), 171 px wide; "driving time" centred under its label (for the usual single-digit hours),
    # "low-speed time" ends on the last letter of its label
    for base, start in (("DRIVE", 415), ("LOW", 769)):
        for i, off in enumerate([0, 25, 50, 62, 87, 112, 124, 149]):
            colon = i in (2, 5)
            model = h["TAXI_MODEL_" + base + "_HI0"] + i if i < 3 else M(base + "0") + (i - 3)
            out.append((f"{base}{i}", model, start + off, 336, 9 if colon else 22, 36))
    out.append(("BTN_RESET", M("BTN_RESET"), 476, 382, 140, 62))   # v1.8.0; the wide layout puts it right of the ride button
    return out


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--art", required=True, help="original art archive (58000+ numbered PNGs)")
    ap.add_argument("--sim", required=True, help="built native/tests/taxi_sim")
    ap.add_argument("--out", required=True)
    ap.add_argument("--preview")
    ap.add_argument("--area", nargs=4, type=int, default=[1104, 420, 52, 10], metavar=("W", "H", "X", "Y"))
    ap.add_argument("--layout", choices=("classic", "wide"), default="classic",
                    help="wide: v1.4.1 layout filling the plug-in area with 21 px text (tools/wide_layout.py)")
    ap.add_argument("--with-options", action="store_true", help="also add OPTIONS-menu buttons (fallback for a first car test)")
    ap.add_argument("--connector", type=int, default=150)
    ap.add_argument("--weight", type=int, default=230)
    a = ap.parse_args()
    AW, AH, AX, AY = a.area

    h = parse_header(HEADER)
    shift = h["TAXI_IMG_BASE"] - SRC_BASE
    comps = components(h)
    models = {c[1] for c in comps}
    if len(models) != len(comps):
        sys.exit("duplicate model id in layout")

    # every (model, image) pair the core can show, plus the static ones
    pairs = [tuple(map(int, l.split())) for l in subprocess.check_output([a.sim, "pairs"], text=True).splitlines()]
    init = {}
    for l in subprocess.check_output([a.sim, "scenario", "init"], text=True).splitlines():
        _, m, i = l.split()
        init[int(m)] = int(i)
    unknown = sorted({m for m, _ in pairs} - models - {h["TAXI_MODEL_HIT"]})
    if unknown:
        sys.exit(f"core uses models that the layout does not place: {unknown}")
    missing_init = sorted(models - set(init))
    if missing_init:
        sys.exit(f"layout places models that the core never initialises: {missing_init}")

    zin = zipfile.ZipFile(a.art)
    have = {int(n[:-4]) for n in zin.namelist() if re.fullmatch(r"\d+\.png", n)}
    hit_id = h["TAXI_MODEL_HIT"] and next(i for m, i in pairs if m == h["TAXI_MODEL_HIT"])
    need = {i for _, i in pairs} - {hit_id}
    drawn = {h["TAXI_IMG_BASE"] + 22, h["TAXI_IMG_BASE"] + 23}   # v1.8.0 the reset button: drawn here, not in the art
    written = {h["TAXI_IMG_BASE"] + n + i for n in (590, 600) for i in range(6)}   # v1.9.0: the discount's text lines, too
    absent = sorted(i - shift for i in need - drawn - written if (i - shift) not in have)
    if absent:
        sys.exit(f"art archive lacks: {absent}")
    unused = sorted(have - {i - shift for i in need})
    print(f"art archive {len(have)} PNGs; core can show {len(need)} of them (+ transparent hit image); unused: {unused}")

    # scale and place
    s = min(AW / SRC_W, AH / SRC_H)
    ox = AX + (AW - SRC_W * s) / 2.0
    oy = AY + (AH - SRC_H * s) / 2.0
    print(f"area {AW}x{AH} @({AX},{AY})  scale {s:.4f}  offset ({ox:.1f},{oy:.1f})")
    placed = []
    for name, mid, x, y, w, hh in comps:
        placed.append((name, mid, round(ox + x * s), round(oy + y * s), max(1, round(w * s)), max(1, round(hh * s))))
    wide_images = None
    if a.layout == "wide":
        sys.path.insert(0, HERE)
        import wide_layout
        placed, wide_images = wide_layout.wide(h, comps, zin, shift, need)
        AW, AH, AX, AY = wide_layout.AREA
        print(f"wide layout: panel {wide_layout.PANEL}, text {wide_layout.TEXT_PX} px, picture scale {wide_layout.S}")
    for name, mid, X, Y, W, H in placed:
        if X < AX or Y < AY or X + W > AX + AW or Y + H > AY + AH:
            sys.exit(f"{name} falls outside the area: {X},{Y},{W},{H}")
    slot = {mid: (W, H) for _, mid, _, _, W, H in placed}

    resized = {}
    for iid in sorted(need):
        if wide_images is not None:
            if iid not in wide_images:
                sys.exit(f"wide layout has no picture for image {iid}")
            resized[iid] = wide_images[iid]
            continue
        if iid in drawn:
            sys.path.insert(0, HERE)
            import wide_layout
            resized[iid] = wide_layout.reset_button(slot[next(m for m, i in pairs if i == iid)], iid == min(drawn), round(28 * s))
            continue
        im = Image.open(io.BytesIO(zin.read(f"{iid - shift}.png"))).convert("RGBA")
        nw, nh = max(1, round(im.size[0] * s)), max(1, round(im.size[1] * s))
        resized[iid] = im if im.size == (nw, nh) else im.resize((nw, nh), Image.LANCZOS)
    for m, i in pairs:                      # every image that can appear in a slot has to fit that slot exactly
        if i != hit_id and resized[i].size != slot[m]:
            sys.exit(f"model {m}: image {i} is {resized[i].size}, slot is {slot[m]}")

    # HmiMain3D enlarges an image component whose width AND height are both under 54 px: the picture is scaled,
    # keeping its aspect, until one side reaches 54 (measured in IDEmu with test rectangles: 20x33 -> 33x54,
    # 34x50 -> 37x54, 40x40 -> 54x54; 59x33 and 20x60 stay as they are). Such slots get a clear strip on top up
    # to MIN_IMAGE_SIDE high and move up by it: nothing is scaled and the glyph stays where it was.
    pad = {}                                # model -> rows of clear strip on top
    for idx, (name, mid, X, Y, W, H) in enumerate(placed):
        if W < MIN_IMAGE_SIDE and H < MIN_IMAGE_SIDE and mid != h["TAXI_MODEL_HIT"]:
            pad[mid] = MIN_IMAGE_SIDE - H
            placed[idx] = (name, mid, X, Y - pad[mid], W, MIN_IMAGE_SIDE)
    padded = {}                             # image -> strip; an image may only sit in slots padded alike
    for m, i in pairs:
        if i == hit_id or m not in pad and i not in padded:
            continue
        want = pad.get(m, 0)
        if padded.setdefault(i, want) != want:
            sys.exit(f"image {i} sits in slots padded differently ({padded[i]} vs {want})")
    for i, top in padded.items():
        if top:
            im = resized[i]
            canvas = Image.new("RGBA", (im.size[0], im.size[1] + top), (0, 0, 0, 0))
            canvas.paste(im, (0, top))
            resized[i] = canvas
    for name, mid, X, Y, W, H in placed:
        if Y < 0:
            sys.exit(f"{name}: the clear strip reaches above the screen ({Y})")
    if pad:
        print(f"small slots raised to {MIN_IMAGE_SIDE} px with a clear strip on top: {len(pad)} slots, "
              f"{sum(1 for v in padded.values() if v)} images")

    out = os.path.abspath(a.out)
    os.makedirs(out, exist_ok=True)
    with zipfile.ZipFile(os.path.join(out, "TaxiMeter_ALL_Images.zip"), "w", zipfile.ZIP_DEFLATED) as zo:
        def put(iid, img):
            buf = io.BytesIO(); img.save(buf, "PNG", optimize=True)
            zi = zipfile.ZipInfo(f"{iid}.png", date_time=(1980, 1, 1, 0, 0, 0)); zi.compress_type = zipfile.ZIP_DEFLATED
            zo.writestr(zi, buf.getvalue())
        # v1.9.0: the text lines have few colours: a palette holds them (nearly) as they are, at a third of the size.
        lines = {h["TAXI_IMG_BASE"] + n + i for n in (500, 510, 590, 600) for i in range(6)}
        # The horse / unicorn / transformation frames as 256-colour PNGs (palette + per-entry alpha): 1.6 MB of RGBA
        # otherwise. The other pictures stay RGBA like every iDriveDeck app's.
        hdr = open(HEADER, encoding="utf-8").read()
        off = lambda n: int(re.search(n + r"\s*=\s*TAXI_IMG_BASE\s*\+\s*(\d+)", hdr).group(1))
        sprites = range(h["TAXI_IMG_BASE"] + off("TAXI_IMG_HORSE"), h["TAXI_IMG_BASE"] + off("TAXI_IMG_SURCH_NORMAL"))
        for iid in sorted(resized):
            img = resized[iid]
            if iid in sprites or iid in lines:
                img = img.quantize(colors=256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE)
            put(iid, img)
        put(hit_id, Image.new("RGBA", (1, 1), (0, 0, 0, 0)))
        sys.path.insert(0, HERE)                          # v1.8.1: the notice page is one picture (also in --layout classic)
        import wide_layout
        notice_id = h["TAXI_IMG_BASE"] + off("TAXI_IMG_NOTICE")
        nx, ny, nx1, ny1 = wide_layout.PANEL
        notice = wide_layout.notice_page((nx1 - nx, ny1 - ny))
        put(notice_id, notice.quantize(colors=256, method=Image.Quantize.FASTOCTREE, dither=Image.Dither.NONE))
    size = os.path.getsize(os.path.join(out, "TaxiMeter_ALL_Images.zip"))
    # HmiMain3D (CHmiIntegrator::addResourceToPluginApplication) rejects a resource file over 1,024,000 bytes and then
    # shows no picture at all ("resource file too large!"). Keep a margin.
    if size > IMAGES_MAX_BYTES:
        sys.exit(f"TaxiMeter_ALL_Images.zip is {size} bytes; the head unit takes at most 1024000 (limit here {IMAGES_MAX_BYTES})")
    print(f"images zip {size} bytes (head unit limit 1024000)")

    # XML in the same shape as LaunchDeck.xml / MhdMaps.xml
    acts = [("특별할인", h["TAXI_ACT_DISCOUNT"]), ("심야", h["TAXI_ACT_LATE"]), ("시외 +20%", h["TAXI_ACT_OUT"]),
            ("sports+ +50%", h["TAXI_ACT_SPORT"]), ("운행 시작/중지", h["TAXI_ACT_RIDE"]), ("리셋 후 시작", h["TAXI_ACT_RESET"])]
    L = ["<?xml version='1.0' encoding='utf-8'?>", "<pluginApps>",
         f'  <pluginApp applicationType="VehicleInformation" applicationWeight="{a.weight}" text="Taxi Meter">',
         '    <entryButton id="1" action="10">', "      <properties>", '        <property id="23" value="2" />',
         "      </properties>", "    </entryButton>", "    <actions>", '      <hmiAction id="10" target="100" />']
    L += [f'      <raAction id="{n}" />' for _, n in acts]
    # OPTIONS > 설정 (state 101): checkboxes as in CarPlay Advanced's menu (raAction + raBoolModel), a status line as
    # ShiftDeck's settings label (raDataModel Richtext, text set by the plugin)
    L += [f'      <hmiAction id="{h["TAXI_ACT_SETTINGS"]}" target="{h["TAXI_STATE_SETTINGS"]}" />',
          f'      <raAction id="{h["TAXI_ACT_SPORT_LINK"]}" />', f'      <raAction id="{h["TAXI_ACT_COPY_LOGS"]}" />',
          f'      <raAction id="{h["TAXI_ACT_UPDATE"]}" />', f'      <raAction id="{h["TAXI_ACT_AUTO"]}" />',
          f'      <hmiAction id="{h["TAXI_ACT_NOTICE"]}" target="{h["TAXI_STATE_NOTICE"]}" />']
    L += ["    </actions>", "    <models>"]
    for name, mid, *_ in placed:
        L.append(f'      <imageIdModel id="{mid}" imageId="{init[mid]}" />')
    L.append(f'      <imageIdModel id="{h["TAXI_MODEL_HIT"]}" imageId="{init[h["TAXI_MODEL_HIT"]]}" />')
    L.append(f'      <imageIdModel id="{h["TAXI_MODEL_NOTICE"]}" imageId="{notice_id}" />')
    L += [f'      <raBoolModel id="{h["TAXI_BOOL_SPORT_LINK"]}" />', f'      <raBoolModel id="{h["TAXI_BOOL_COPY_LOGS"]}" />',
          f'      <raBoolModel id="{h["TAXI_BOOL_UPDATE"]}" />', f'      <raBoolModel id="{h["TAXI_BOOL_AUTO"]}" />',
          f'      <raDataModel id="{h["TAXI_TEXT_STATUS"]}" modelType="Richtext" />',
          f'      <raDataModel id="{h["TAXI_TEXT_VERSION"]}" modelType="Richtext" />']
    L += ["    </models>", "    <hmiStates>", '      <hmiState id="100" text="Taxi Meter">']
    L.append("        <optionComponents>")
    L.append(f'          <button id="29" action="{h["TAXI_ACT_SETTINGS"]}" text="TAXI METER SETTING" />')
    if a.with_options:
        for i, (label, n) in enumerate(acts):
            L.append(f'          <button id="{30 + i}" action="{n}" text={quoteattr(label)} />')
    L.append("        </optionComponents>")
    L.append("        <components>")
    for i, (name, mid, X, Y, W, H) in enumerate(placed):
        L += [f'          <image id="{200 + i}" model="{mid}">', "            <properties>",
              f'              <property id="20" value="{X}" />', f'              <property id="21" value="{Y}" />',
              f'              <property id="9" value="{W}" />', f'              <property id="10" value="{H}" />',
              '              <property id="2" value="false" />', '              <property id="3" value="true" />',
              "            </properties>", "          </image>"]
    by_name = {p[0]: p for p in placed}
    hit = [("BTN_LATE", "TAXI_ACT_LATE"), ("BTN_OUT", "TAXI_ACT_OUT"), ("BTN_SPORT", "TAXI_ACT_SPORT"),
           ("BTN_DISCOUNT", "TAXI_ACT_DISCOUNT"), ("BTN_RIDE", "TAXI_ACT_RIDE"), ("BTN_RESET", "TAXI_ACT_RESET")]   # focus order = declaration order
    for i, (nm, act) in enumerate(hit):
        _, _, X, Y, W, H = by_name[nm]
        L += [f'          <button id="{300 + i}" action="{h[act]}" imageModel="{h["TAXI_MODEL_HIT"]}">', "            <properties>",
              f'              <property id="20" value="{X}" />', f'              <property id="21" value="{Y}" />',
              f'              <property id="9" value="{W}" />', f'              <property id="10" value="{H}" />',
              "            </properties>", "          </button>"]
    L += ["        </components>", "      </hmiState>"]
    L += [f'      <hmiState id="{h["TAXI_STATE_SETTINGS"]}" parentId="100" text="TAXI METER SETTING">', "        <components>",
          f'          <checkbox id="310" action="{h["TAXI_ACT_SPORT_LINK"]}" model="{h["TAXI_BOOL_SPORT_LINK"]}" text="드라이브 모드 연동" />',
          f'          <checkbox id="317" action="{h["TAXI_ACT_AUTO"]}" model="{h["TAXI_BOOL_AUTO"]}" text="할증 자동 (심야·시외)" />',
          f'          <checkbox id="311" action="{h["TAXI_ACT_COPY_LOGS"]}" model="{h["TAXI_BOOL_COPY_LOGS"]}" text="로그를 USB에 복사" />',
          f'          <checkbox id="313" action="{h["TAXI_ACT_UPDATE"]}" model="{h["TAXI_BOOL_UPDATE"]}" text="USB에서 업데이트 설치" />',
          f'          <label id="312" model="{h["TAXI_TEXT_STATUS"]}" />',
          f'          <button id="316" action="{h["TAXI_ACT_NOTICE"]}" text="유상 운송 금지 안내" />',
          f'          <label id="314" model="{h["TAXI_TEXT_VERSION"]}" />', "        </components>", "      </hmiState>"]
    # v1.8.1: the notice page (운송법), a picture only, as RoadJet's page; BACK returns to the settings
    L += [f'      <hmiState id="{h["TAXI_STATE_NOTICE"]}" parentId="{h["TAXI_STATE_SETTINGS"]}" text="유상 운송 금지 안내">',
          "        <components>", f'          <image id="320" model="{h["TAXI_MODEL_NOTICE"]}">', "            <properties>",
          f'              <property id="20" value="{nx}" />', f'              <property id="21" value="{ny}" />',
          f'              <property id="9" value="{nx1 - nx}" />', f'              <property id="10" value="{ny1 - ny}" />',
          '              <property id="2" value="false" />', '              <property id="3" value="true" />',
          "            </properties>", "          </image>", "        </components>", "      </hmiState>"]
    L += ["    </hmiStates>", "  </pluginApp>", "</pluginApps>"]
    xml_text = "\n".join(L) + "\n"
    ET.fromstring(xml_text.encode("utf-8"))
    open(os.path.join(out, "TaxiMeter.xml"), "w", encoding="utf-8", newline="\n").write(xml_text)

    man = f"""<?xml version='1.0' encoding='utf-8'?>
<plugin>
  <name>TaxiMeter</name>
  <type>App</type>
  <file>{{pluginDir}}/TaxiMeter</file>
  <config>
    <autoStart>yes</autoStart>
    <dependencies>
      <pluginAppConnector>
        <type>Etch</type>
        <id>{a.connector}</id>
        <asyncCallbacks>yes</asyncCallbacks>
      </pluginAppConnector>
    </dependencies>
    <parameters>
      <DescFile>{{pluginDir}}/TaxiMeter.xml</DescFile>
      <ImageDBFile>{{pluginDir}}/TaxiMeter_ALL_Images.zip</ImageDBFile>
    </parameters>
  </config>
</plugin>"""
    ET.fromstring(man.encode("utf-8"))
    open(os.path.join(out, "TaxiMeter.manifest"), "w", encoding="utf-8", newline="\n").write(man)

    if a.preview:
        os.makedirs(a.preview, exist_ok=True)
        for scen in ("normal", "sport"):
            state = dict(init)
            for l in subprocess.check_output([a.sim, "scenario", scen], text=True).splitlines():
                _, m, i = l.split(); state[int(m)] = int(i)
            canvas = Image.new("RGBA", (max(AX * 2 + AW, 1280), max(AY * 2 + AH, 480)), (30, 30, 34, 255))
            d = ImageDraw.Draw(canvas)
            d.rectangle([AX, AY, AX + AW - 1, AY + AH - 1], outline=(90, 90, 100, 255))
            for name, mid, X, Y, W, H in placed:
                canvas.alpha_composite(resized[state[mid]], (X, Y))
            for nm, _ in hit:
                _, _, X, Y, W, H = by_name[nm]
                d.rectangle([X - 1, Y - 1, X + W, Y + H], outline=(0, 200, 230, 255))
            canvas.convert("RGB").save(os.path.join(a.preview, f"preview_{scen}.png"))
        canvas = Image.new("RGBA", (max(AX * 2 + AW, 1280), max(AY * 2 + AH, 480)), (8, 10, 14, 255))
        canvas.alpha_composite(notice, (nx, ny))
        canvas.convert("RGB").save(os.path.join(a.preview, "preview_notice.png"))
    print("written to", out)


main()
