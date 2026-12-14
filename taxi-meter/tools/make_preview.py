#!/usr/bin/env python3
"""Build preview/TaxiMeter_preview.html from the files that are actually installed:

  manifests/TaxiMeter.xml + TaxiMeter_ALL_Images.zip   -> placement and pictures (already scaled to the car area)
  native/src/common/taxi_meter.c                       -> compiled to WebAssembly, the same fare logic as the car

  python3 tools/make_preview.py [--xml native/manifests/TaxiMeter.xml] [--zip ...] [--wasm build/taxi.wasm] [--out preview/...]
The wasm is built with:  clang --target=wasm32 -O2 -nostdlib -ffreestanding -Itools/preview/include -Inative/src/common
                          -Wl,--no-entry -Wl,--export-dynamic -fvisibility=hidden tools/preview/wasm_api.c native/src/common/taxi_meter.c
"""
import argparse, base64, json, os, re, subprocess, sys, zipfile
import xml.etree.ElementTree as ET

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE, "..")


def build_wasm(path):
    cmd = ["clang", "--target=wasm32", "-O2", "-nostdlib", "-ffreestanding", "-I" + os.path.join(HERE, "preview", "include"),
           "-I" + os.path.join(ROOT, "native", "src", "common"), "-Wl,--no-entry", "-Wl,--export-dynamic", "-fvisibility=hidden",
           "-o", path, os.path.join(HERE, "preview", "wasm_api.c"), os.path.join(ROOT, "native", "src", "common", "taxi_meter.c")]
    subprocess.check_call(cmd)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--xml", default=os.path.join(ROOT, "native", "manifests", "TaxiMeter.xml"))
    ap.add_argument("--zip", default=os.path.join(ROOT, "native", "manifests", "TaxiMeter_ALL_Images.zip"))
    ap.add_argument("--wasm", default="/tmp/taxi_preview.wasm")
    ap.add_argument("--version", default=open(os.path.join(ROOT, "native", "VERSION")).read().strip())
    ap.add_argument("--out", default=os.path.join(ROOT, "preview", "TaxiMeter_preview.html"))
    a = ap.parse_args()
    build_wasm(a.wasm)

    root = ET.parse(a.xml).getroot()
    app = root.find("pluginApp")
    init = {int(m.get("id")): int(m.get("imageId")) for m in app.iter("imageIdModel")}
    main_state = next(s for s in app.iter("hmiState") if s.get("id") == "100")
    comps, hits = [], []
    def props(el):
        return {int(p.get("id")): p.get("value") for p in el.iter("property")}
    for el in main_state.find("components"):
        p = props(el)
        box = [int(p[20]), int(p[21]), int(p[9]), int(p[10])]
        if el.tag == "image":
            comps.append({"model": int(el.get("model")), "box": box})
        elif el.tag == "button":
            hits.append({"action": int(el.get("action")), "box": box})
    options = [{"text": b.get("text"), "action": int(b.get("action"))} for b in main_state.find("optionComponents")]
    settings_state = next(s for s in app.iter("hmiState") if s.get("parentId") == "100")
    settings = [{"tag": c.tag, "text": c.get("text"), "action": c.get("action")} for c in settings_state.find("components")]

    z = zipfile.ZipFile(a.zip)
    imgs = {int(n[:-4]): base64.b64encode(z.read(n)).decode() for n in z.namelist() if re.fullmatch(r"\d+\.png", n)}
    W = max(c["box"][0] + c["box"][2] for c in comps) + min(c["box"][0] for c in comps)
    H = max(c["box"][1] + c["box"][3] for c in comps) + min(c["box"][1] for c in comps)
    data = {"comps": comps, "hits": hits, "init": init, "imgs": imgs, "options": options, "settings": settings,
            "wasm": base64.b64encode(open(a.wasm, "rb").read()).decode(), "W": W, "H": H, "version": a.version}
    html = open(os.path.join(HERE, "preview", "template.html"), encoding="utf-8").read()
    html = html.replace("__DATA__", json.dumps(data, ensure_ascii=False, separators=(",", ":"))).replace("__VERSION__", a.version)
    os.makedirs(os.path.dirname(os.path.abspath(a.out)), exist_ok=True)
    open(a.out, "w", encoding="utf-8").write(html)
    print(f"{a.out}: {len(comps)} images, {len(hits)} buttons, {len(imgs)} pictures, canvas {W}x{H}, {len(html)//1024} KB")


if __name__ == "__main__":
    main()
