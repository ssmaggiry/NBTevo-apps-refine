#!/usr/bin/env python3
"""MhdMaps.xml, its images and mhd_maps.cpp must agree."""
import os, re, struct, sys, zipfile
import xml.etree.ElementTree as ET

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
xml = ET.parse(os.path.join(ROOT, "plugin", "MhdMaps.xml")).getroot()
src = open(os.path.join(ROOT, "src", "mhd_maps.cpp"), encoding="utf-8").read()
zpath = os.path.join(ROOT, "plugin", "MhdMaps_ALL_Images.zip")
z = zipfile.ZipFile(zpath)
names_in_zip = set(z.namelist())
fails = []


def check(ok, what):
    if not ok:
        fails.append(what); print("FAIL " + what)


models = [m for kind in ("raDataModel", "raBoolModel", "imageIdModel") for m in xml.iter(kind)]
actions = [a for kind in ("hmiAction", "raAction") for a in xml.iter(kind)]
states = {s.get("id"): s for s in xml.iter("hmiState")}
for name, items in (("model", models), ("action", actions), ("state", list(xml.iter("hmiState"))),
                    ("component", [c for c in xml.iter() if c.tag in ("button", "label", "image", "checkbox")])):
    ids = [i.get("id") for i in items]
    check(len(ids) == len(set(ids)), f"{name} ids are unique")
mids, aids = {m.get("id") for m in models}, {a.get("id") for a in actions}
for c in xml.iter():
    if c.tag in ("button", "label", "image", "checkbox"):
        for key in ("model", "imageModel"):
            check(c.get(key) in mids | {None}, f"{c.tag} {c.get('id')}: {key} exists")
        check(c.get("action") in aids | {None}, f"{c.tag} {c.get('id')}: action exists")
for a in xml.iter("hmiAction"):
    check(a.get("target") in states, f"action {a.get('id')}: target state exists")
for s in states.values():
    check(s.get("parentId") in set(states) | {None}, f"state {s.get('id')}: parent exists")
    check(len(s.findall("components/*")) <= 60, f"state {s.get('id')}: at most 60 components")
    for c in s.findall("components/*"):
        p = {i.get("id"): int(i.get("value")) for i in c.iter("property") if i.get("value").isdigit()}
        if "20" in p and c.tag != "x":
            check(p["20"] >= 16 and p["20"] + p["9"] <= 1244 and p["21"] >= 11 and p["21"] + p["10"] <= 465,
                  f"component {c.get('id')} inside the screen area")
check("103" not in states, "no confirmation page: the HMI would show it as a preview")
check({b.get("id"): b.get("action") for b in xml.iter("button")}["412"] in {a.get("id") for a in xml.iter("raAction")}, "the clear button opens no page")
rows = states["101"].findall("components/*")
def top(c):
    return int(next(p for p in c.iter("property") if p.get("id") == "21").get("value"))
check([(c.get("action"), top(c)) for c in rows if c.tag == "button"] == [("55", 14), ("48", 89), ("49", 164)],
      "the settings rows: logging mode, copy logs, update")
check(rows[-1].get("model") == "99" and top(rows[-1]) == 394, "the version is on the sixth (bottom) row of the settings page")
for c in rows:
    if c.tag == "button":
        i = rows.index(c)
        check(rows[i - 1].tag == "image" and top(rows[i - 1]) == top(c), f"button {c.get('id')} lies on its picture")
for number in range(56431, 56439):   # shown by number from the plugin
    check(f"{number}.png" in names_in_zip, f"image {number} is in the zip")
names = set(z.namelist())
for m in xml.iter("imageIdModel"):
    check(m.get("imageId") + ".png" in names, f"image {m.get('imageId')} is in the zip")
for n in names:
    data = z.read(n)
    w, h = struct.unpack(">II", data[16:24])
    check(open(os.path.join(ROOT, "images", n), "rb").read() == data, f"{n} is the one in images/")
check(os.path.getsize(zpath) <= 1024000, "image zip at most 1,024,000 bytes")
shown = {m.get("id"): m.get("imageId") for m in xml.iter("imageIdModel")}
check(shown["83"] == "56420" and all(shown[str(i)] == "56002" for i in [60, *range(70, 76)]), "the menu's preview starts with the logo alone")
check([c.get("id") for c in states["100"].findall("components/*")][-1] == "250", "the preview picture lies on top")
ra = {a.get("id") for a in xml.iter("raAction")}
handled = set(re.findall(r"addHandler\((\d+)u, action\)", src))
handled |= {re.search(rf"\b{k} = (\d+)u", src).group(1) for k in re.findall(r"addHandler\((k\w+), action\)", src)}
check(ra == handled, f"every raAction has a handler ({sorted(ra ^ handled)})")
print("resources: " + ("FAILED" if fails else "ok"))
sys.exit(bool(fails))
