"""Other apps' manifests live in reference/ (copied from iDriveDeck) for the collision checks.
TaxiMeter resources, plugin source and core must agree: ids, actions, ports, archive contents."""
import glob
import os
import re
import subprocess
import unittest
import xml.etree.ElementTree as ET
import zipfile

NATIVE = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
SIM = os.path.join(NATIVE, "build", "taxi_sim")


def read(*parts):
    with open(os.path.join(NATIVE, *parts), encoding="utf-8") as f:
        return f.read()


def slurp(path):
    with open(path, encoding="utf-8") as f:
        return f.read()


def header_values():
    return {k: int(v) for k, v in re.findall(r"\b(TAXI_(?:MODEL|ACT|IMG_BASE|BOOL|TEXT|STATE)\w*)\s*=\s*(\d+)", read("src", "common", "taxi_meter.h"))}


class TaxiResourcesTest(unittest.TestCase):
    def setUp(self):
        self.xml = ET.fromstring(read("manifests", "TaxiMeter.xml").encode("utf-8"))
        self.archive = zipfile.ZipFile(os.path.join(NATIVE, "manifests", "TaxiMeter_ALL_Images.zip"))
        self.addCleanup(self.archive.close)
        self.pngs = {int(n[:-4]) for n in self.archive.namelist() if re.fullmatch(r"\d+\.png", n)}

    def test_every_image_the_core_can_show_is_in_the_archive(self):
        pairs = [tuple(map(int, l.split())) for l in subprocess.check_output([SIM, "pairs"], text=True).splitlines()]
        self.assertGreater(len(pairs), 100)
        self.assertEqual(sorted({i for _, i in pairs} - self.pngs), [])

    def test_xml_models_and_components_are_consistent(self):
        models = {int(m.get("id")): int(m.get("imageId")) for m in self.xml.iter("imageIdModel")}
        for image_id in models.values():
            self.assertIn(image_id, self.pngs)
        for comp in list(self.xml.iter("image")):
            self.assertIn(int(comp.get("model")), models)
        for button in self.screen_buttons():
            self.assertIn(int(button.get("imageModel")), models)
        shown = {int(c.get("model")) for c in self.xml.iter("image")}
        slots = set(int(l.split()[1]) for l in subprocess.check_output([SIM, "scenario", "init"], text=True).splitlines())
        self.assertTrue(slots <= set(models), "the core updates a model the XML does not define")
        self.assertTrue(shown <= set(models))

    def test_the_preview_picture_is_the_last_one_and_in_the_middle_of_the_preview(self):
        h = header_values()
        page = next(s for s in self.xml.iter("hmiState") if s.get("id") == "100").find("components")
        pictures = [c for c in page if c.tag == "image"]
        self.assertEqual(int(pictures[-1].get("model")), h["TAXI_MODEL_COVER"])
        size = {q.get("id"): q.get("value") for q in pictures[-1].iter("property")}
        x, y, w, high = (int(size[k]) for k in ("20", "21", "9", "10"))
        png = self.archive.read("%d.png" % 60580)                # what is in it: see the checks in tools/make_cover.py
        self.assertEqual((int.from_bytes(png[16:20], "big"), int.from_bytes(png[20:24], "big")), (w, high))
        self.assertEqual((x + w // 2, y + high // 2), (167, 238))    # the middle of the car's preview, measured on a photo
        self.assertLessEqual(len(page), 60)
        self.assertLessEqual(os.path.getsize(self.archive.filename), 1024000)

    def screen_buttons(self):
        """The six hit areas on the meter picture (the OPTIONS button has no picture)."""
        return [b for b in self.xml.iter("button") if b.get("imageModel")]

    def test_buttons_raise_the_actions_the_plugin_handles(self):
        h = header_values()
        screen = {h[k] for k in ("TAXI_ACT_DISCOUNT", "TAXI_ACT_LATE", "TAXI_ACT_OUT", "TAXI_ACT_SPORT", "TAXI_ACT_RIDE",
                                 "TAXI_ACT_RESET")}
        settings = {h["TAXI_ACT_COPY_LOGS"], h["TAXI_ACT_UPDATE"]}
        declared = {int(a.get("id")) for a in self.xml.iter("raAction")}
        pressed = {int(b.get("action")) for b in self.screen_buttons()}
        ticked = {int(c.get("action")) for c in self.xml.iter("checkbox")}
        self.assertEqual(declared, screen | settings)
        self.assertEqual(pressed, screen)
        self.assertEqual(ticked, settings)
        source = read("src", "plugins", "taxi_deck.cpp")
        handled = set(re.findall(r"addHandler\(static_cast<unsigned>\((TAXI_ACT_\w+)\)", source))
        self.assertEqual({h[n] for n in handled}, screen | settings)

    def test_settings_page_is_reachable_and_its_models_exist(self):
        h = header_values()
        go = [a for a in self.xml.iter("hmiAction") if int(a.get("id")) == h["TAXI_ACT_SETTINGS"]]
        self.assertEqual(len(go), 1)
        self.assertEqual(int(go[0].get("target")), h["TAXI_STATE_SETTINGS"])
        options = [b for o in self.xml.iter("optionComponents") for b in o.iter("button")]
        self.assertIn(h["TAXI_ACT_SETTINGS"], {int(b.get("action")) for b in options})
        page = [s for s in self.xml.iter("hmiState") if int(s.get("id")) == h["TAXI_STATE_SETTINGS"]]
        self.assertEqual(len(page), 1)
        self.assertEqual(page[0].get("parentId"), "100")
        bools = {int(m.get("id")) for m in self.xml.iter("raBoolModel")}
        self.assertEqual(bools, {h["TAXI_BOOL_COPY_LOGS"], h["TAXI_BOOL_UPDATE"]})
        for c in page[0].iter("checkbox"):
            self.assertIn(int(c.get("model")), bools)
        texts = {int(m.get("id")) for m in self.xml.iter("raDataModel")}
        self.assertEqual(texts, {h["TAXI_TEXT_STATUS"], h["TAXI_TEXT_BLANK"], h["TAXI_TEXT_VERSION"]})
        # v1.8.1: a page shows six rows; the owner's order: the checkboxes, the message line (empty at rest),
        # v1.9.1 an empty row, notice, version: the version is the last row of the first screen
        rows = [(c.tag, int(c.get("model") or c.get("action"))) for c in page[0].find("components")]
        self.assertEqual(rows, [("checkbox", h["TAXI_BOOL_COPY_LOGS"]),
                                ("checkbox", h["TAXI_BOOL_UPDATE"]), ("label", h["TAXI_TEXT_STATUS"]), ("label", h["TAXI_TEXT_BLANK"]),
                                ("button", h["TAXI_ACT_NOTICE"]), ("label", h["TAXI_TEXT_VERSION"])])
        ids = [int(c.get("id")) for c in self.xml.iter() if c.get("id") and c.tag in ("image", "button", "checkbox", "label")]
        self.assertEqual(len(ids), len(set(ids)), "component ids must be unique")

    def test_notice_page_opens_from_the_settings(self):
        h = header_values()
        go = {int(a.get("id")): int(a.get("target")) for a in self.xml.iter("hmiAction")}
        self.assertEqual(go[h["TAXI_ACT_NOTICE"]], h["TAXI_STATE_NOTICE"])
        page = [s for s in self.xml.iter("hmiState") if int(s.get("id")) == h["TAXI_STATE_NOTICE"]]
        self.assertEqual(len(page), 1)
        self.assertEqual(int(page[0].get("parentId")), h["TAXI_STATE_SETTINGS"])
        self.assertEqual([int(c.get("model")) for c in page[0].iter("image")], [h["TAXI_MODEL_NOTICE"]])
        ids = [int(a.get("id")) for a in self.xml.iter() if a.tag in ("hmiAction", "raAction")]
        self.assertEqual(len(ids), len(set(ids)))
        models = [int(m.get("id")) for m in self.xml.iter() if m.tag in ("imageIdModel", "raBoolModel", "raDataModel")]
        self.assertEqual(len(models), len(set(models)))

    def test_messages_fit_the_settings_line(self):
        # about 36 characters fit; %s: a version such as 10.10.10, %d: up to two digits
        src = read("src", "plugins", "taxi_deck.cpp")
        texts = re.findall(r'(?:status\(|snprintf\(text, sizeof text, )"([^"]*)"', src[src.index("bool onUpdate"):src.index("public:")])
        self.assertGreater(len(texts), 12)
        for t in texts:
            if not t.startswith(("TaxiMeter v", "%s (")):
                self.assertLessEqual(len(t.replace("%s", "10.10.10").replace("%d", "9")), 36, t)

    def test_each_button_sits_on_its_picture(self):
        def box(comp):
            p = {int(x.get("id")): int(x.get("value")) for x in comp.iter("property") if x.get("id") in ("20", "21", "9", "10")}
            return (p[20], p[21], p[9], p[10])
        pictures = {int(c.get("model")): box(c) for c in self.xml.iter("image")}
        h = header_values()
        under = {"TAXI_ACT_DISCOUNT": "TAXI_MODEL_BTN_DISCOUNT", "TAXI_ACT_LATE": "TAXI_MODEL_BTN_LATE", "TAXI_ACT_OUT": "TAXI_MODEL_BTN_OUT",
                 "TAXI_ACT_SPORT": "TAXI_MODEL_BTN_SPORT", "TAXI_ACT_RIDE": "TAXI_MODEL_BTN_RIDE",
                 "TAXI_ACT_RESET": "TAXI_MODEL_BTN_RESET"}
        row = sorted((pictures[h["TAXI_MODEL_BTN_" + n]][0], n) for n in ("LATE", "OUT", "DISCOUNT", "SPORT"))
        self.assertEqual([n for _, n in row], ["LATE", "OUT", "DISCOUNT", "SPORT"])       # the owner, 2027-01-01
        self.assertEqual([int(b.get("action")) for b in self.screen_buttons()][:4], [h["TAXI_ACT_" + n] for _, n in row])
        for button in self.screen_buttons():
            action = int(button.get("action"))
            name = next(n for n in under if h[n] == action)
            self.assertEqual(box(button), pictures[h[under[name]]], name)

    def test_connector_id_and_image_ids_do_not_collide_with_other_apps(self):
        mine = ET.parse(os.path.join(NATIVE, "manifests", "TaxiMeter.manifest")).getroot().find(".//pluginAppConnector/id").text
        taxi_images = {int(m.get("imageId")) for m in self.xml.iter("imageIdModel")}
        for path in glob.glob(os.path.join(NATIVE, "manifests", "*.manifest")) + glob.glob(os.path.join(NATIVE, "reference", "*.manifest")):
            if path.endswith("TaxiMeter.manifest"):
                continue
            other = re.findall(r"<id>(\d+)</id>", slurp(path))
            self.assertNotIn(mine, other, os.path.basename(path))
        for path in glob.glob(os.path.join(NATIVE, "manifests", "*.xml")) + glob.glob(os.path.join(NATIVE, "reference", "*.xml")):
            if path.endswith("TaxiMeter.xml"):
                continue
            ids = {int(x) for x in re.findall(r'imageId="(\d+)"', slurp(path))}
            self.assertFalse(ids & taxi_images, os.path.basename(path))
        for path in glob.glob(os.path.join(NATIVE, "manifests", "*_ALL_Images.zip")) + glob.glob(os.path.join(NATIVE, "reference", "*_ALL_Images.zip")):
            if path.endswith("TaxiMeter_ALL_Images.zip"):
                continue
            with zipfile.ZipFile(path) as other:
                theirs = {int(n[:-4]) for n in other.namelist() if re.fullmatch(r"\d+\.png", n)}
            self.assertFalse(theirs & self.pngs, os.path.basename(path))

    def test_no_image_component_is_enlarged_by_the_hmi(self):
        # HmiMain3D scales up an image component smaller than 54 px on both sides (measured in IDEmu)
        root = ET.parse(os.path.join(NATIVE, "manifests", "TaxiMeter.xml")).getroot()
        for el in root.iter("image"):
            p = {q.get("id"): int(q.get("value")) for q in el.iter("property") if q.get("id") in ("9", "10")}
            self.assertTrue(p["9"] >= 54 or p["10"] >= 54, f"image model {el.get('model')} is {p['9']}x{p['10']}")

    def test_state_has_room_for_its_components(self):
        # IDEmu drew only the first 60 components of a state
        root = ET.parse(os.path.join(NATIVE, "manifests", "TaxiMeter.xml")).getroot()
        for st in root.iter("hmiState"):
            comps = st.find("components")
            self.assertLessEqual(len(list(comps)) if comps is not None else 0, 60, st.get("id"))

    def test_runtime_strings_are_ascii(self):
        # The car's HMI shows strings sent at run time as Latin-1: Korean there turned into mojibake (v1.4).
        # Korean belongs in the XML (text="...") or in images; every literal in the plugin code must be ASCII.
        import re
        src = read("src", "plugins", "taxi_deck.cpp")
        code = re.sub(r"//[^\n]*", "", src)
        bad = [l for l in re.findall(r'"((?:[^"\\]|\\.)*)"', code) if any(ord(c) > 127 for c in l)]
        self.assertEqual(bad, [], "non-ASCII string sent at run time")

    def test_images_fit_the_head_unit_limit(self):
        # HmiMain3D refuses a resource file over 1,024,000 bytes (CHmiIntegrator: "resource file too large!")
        size = os.path.getsize(os.path.join(NATIVE, "manifests", "TaxiMeter_ALL_Images.zip"))
        self.assertLessEqual(size, 1000000)

    def test_nothing_is_asked_of_the_car_and_no_program_is_started(self):
        plugin = re.sub(r"//[^\n]*", "", read("src", "plugins", "taxi_deck.cpp"))
        for word in ("socket", "fork", "spawn", "exec(", "shift-deck-qnx", "kill("):
            self.assertNotIn(word, plugin)
        for script in ("build_taxi.sh", "build_taxi_docker.sh"):     # the updates up to 1.8.5 insist on the file
            self.assertIn("src/workers/retired_worker.c -o out/shift-deck-qnx", read(script))


if __name__ == "__main__":
    unittest.main()
