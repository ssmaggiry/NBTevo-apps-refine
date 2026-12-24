"""1.4.0: "Car and HUD type" (in the main menu since 1.4.2, in "Setup" since CPA_own v1.5; "MINI + HUD" since 1.5.3, ghackt issue
#45, CPA_own ids 163/164). The menu XMLs, the plugin's
table (cpm.cpp kCars), the texts and hud.h's words agree."""
import re, subprocess, sys, tempfile, unittest, zipfile
import xml.etree.ElementTree as ET
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent


def app_of(path):
    t = path.read_text()
    return ET.fromstring(t[t.index('<pluginApps'):]).find('pluginApp')


@unittest.skip('CPA Refine 1.1.0: the HUD-only menu is our own (tools/refine_menu.py, tests/test_refine_v110.py)')
class MenuCarType(unittest.TestCase):
    def cars(self):
        cpm = (ROOT / 'src' / 'cpm.cpp').read_text()
        block = cpm[cpm.index('const CarType kCars[kNCars] = {'):]
        block = block[:block.index('};')]
        return [(int(a), int(m), w, l) for a, m, w, l in re.findall(r'\{ (\d+), (\d+), "([^"]+)", "([^"]+)" \}', block)]

    def test_table(self):
        self.assertEqual([c[2] for c in self.cars()], ['auto', '6wa', '6wb', '6wb_hud', 'mini', 'mini_hud', 'g_series'])  # v1.9.01: G series
        self.assertIn('const int kNCars = 7;', (ROOT / 'src' / 'cpm.cpp').read_text())

    def test_both_menus_have_the_submenu(self):
        for f in ('CarPlayMenu.xml', 'CarPlayMenu-hud.xml'):
            app = app_of(ROOT / 'plugin' / f)
            main = app.find("hmiStates/hmiState[@id='20']/components")
            setup = app.find("hmiStates/hmiState[@id='159']/components")
            self.assertNotIn('120', [c.get('action') for c in main], f)          # v1.5: not in the main menu any more
            acts = [c.get('action') for c in setup]
            self.assertEqual(acts[0], '120', f)       # v1.5: Setup > Car and HUD type > (v1.9.09: Debug logs > gone, one row in Setup)
            self.assertIn('161', [c.get('action') for c in main], f)             # Setup >
            self.assertEqual(app.find("actions/hmiAction[@id='161']").get('target'), '159', f)
            self.assertEqual(app.find("actions/hmiAction[@id='120']").get('target'), '121', f)
            radios = app.find("hmiStates/hmiState[@id='121']/components").findall('radiobutton')
            got = [(int(r.get('action')), int(r.get('model'))) for r in radios]
            cars = [(a, m) for a, m, _, _ in self.cars()]
            self.assertEqual(got, cars[1:] + cars[:1], f)  # v1.9.06: Other (automatic), kCars' first, last in the list
            for a, m, _, _ in self.cars():
                self.assertIsNotNone(app.find("actions/raAction[@id='%d']" % a), f)
                self.assertIsNotNone(app.find("models/raBoolModel[@id='%d']" % m), f)

    def test_texts_in_every_language(self):
        with tempfile.TemporaryDirectory() as d:
            out = Path(d, 't.zip')
            subprocess.run([sys.executable, '-I', str(ROOT / 'src' / 'texts.py'), str(out)], check=True)
            with zipfile.ZipFile(out) as z:
                for n in z.namelist():
                    body = z.read(n).decode('utf-8')
                    for i in list(range(26, 32)) + [33, 36, 37, 45, 59, 60, 61, 62]:  # v1.5: 32 (Restart CarPlay), 40 (lane row) gone; v1.8.03: 38, 39 gone
                        self.assertRegex(body, r'(?m)^%d=.+$' % i, n)
        app = app_of(ROOT / 'plugin' / 'CarPlayMenu.xml')
        tid = {int(m.get('id')): int(m.get('textId')) for m in app.find('models') if m.get('textId')}
        radios = app.find("hmiStates/hmiState[@id='121']/components").findall('radiobutton')
        self.assertEqual([tid[int(r.get('textModel'))] for r in radios], [28, 29, 30, 31, 37, 63, 27])  # v1.9.01: G series; v1.9.06: 27 last

    def test_main_page_rows(self):
        # one Media/Radio entry only; v1.5.03: "Restart CarPlay" (144) taken out (car: it ended CarPlay, no new session came)
        for f in ('CarPlayMenu.xml', 'CarPlayMenu-hud.xml'):
            t = (ROOT / 'plugin' / f).read_text()
            apps = ET.fromstring(t[t.index('<pluginApps'):]).findall('pluginApp')
            self.assertEqual(len(apps), 1, f)
            self.assertIsNone(apps[0].get('entryButtonFocusID'), f)
            self.assertNotIn('action="144"', t, f)
            self.assertNotIn('id="179"', t, f)
        app = app_of(ROOT / 'plugin' / 'CarPlayMenu.xml')
        comps = list(app.find("hmiStates/hmiState[@id='20']/components"))
        acts = [c.get('action') for c in comps]
        # v1.5.02: Full-screen, directions in HUD, > Setup, Copy logs, Install update, Restart head unit, > Tests,
        # > iDrive control, Restart to apply
        # v1.5: no Tests; v1.6: no Restart to apply (9); v1.9.09: separators (no action) before Copy logs and Restart head unit
        self.assertEqual(acts, ['5', '8', '161', None, '151', '155', None, '196', '40', '207'])
        r = comps[acts.index('196')]                         # v1.5.02: Restart head unit, a square like the USB rows
        self.assertEqual((r.tag, r.get('id'), r.get('model'), r.get('textModel')), ('checkbox', '199', '197', '198'))
        hud = app_of(ROOT / 'plugin' / 'CarPlayMenu-hud.xml')
        self.assertEqual([c.get('action') for c in hud.find("hmiStates/hmiState[@id='20']/components")],
                         ['8', '161', None, '151', '155', None, '196', '207'])  # v1.5: Restart head unit in both menus, no Tests
        self.assertEqual([c.get('action') for c in hud.find("hmiStates/hmiState[@id='159']/components")],
                         ['120', None, '230', '234', '238', '242', '470', None, '147'])  # v1.8.03: the four options; v1.9.09: header, Debug log; v1.9.16; v1.9.18: no night colours
        cpm = (ROOT / 'src' / 'cpm.cpp').read_text()
        self.assertNotIn('onRestartCarPlay', cpm)
        self.assertNotIn('kModelRestartCarPlay', cpm)

    def test_one_debug_log_row(self):
        # v1.9.09 (the owner, 2026-12-13): one "Debug log" row at the end of Setup for both logs (debug_log, and hud_debug follows
        # it in cpm.cpp); the Debug logs page (81) and its HUD debug log row are gone from both menus
        for f in ('CarPlayMenu.xml', 'CarPlayMenu-hud.xml'):
            app = app_of(ROOT / 'plugin' / f)
            self.assertIsNone(app.find("hmiStates/hmiState[@id='81']"), f)
            rows = [(c.tag, c.get('action')) for c in app.find("hmiStates/hmiState[@id='159']/components")]
            self.assertEqual(rows[-2:], [('separator', None), ('checkbox', '147')], f)
            self.assertNotIn('action="108"', ET.tostring(app.find('hmiStates'), encoding='unicode'), f)
        cpm = (ROOT / 'src' / 'cpm.cpp').read_text()
        self.assertIn('{ "debug_log", 147, 148, "CarPlay debug log", false }', cpm)
        t = cpm[cpm.index('if (i == OPT_DBG) {'):]
        self.assertIn('optPath(OPT_HUDDBG', t[:t.index('return true;')])

    def test_every_row_has_a_description(self):
        # v1.9.09: every row's previewModel is an raPreviewModel of a page with one label, in both menus
        for f in ('CarPlayMenu.xml', 'CarPlayMenu-hud.xml'):  # v1.9.18: no Tests folder (-hud-tests.xml)
            app = app_of(ROOT / 'plugin' / f)
            models = {m.get('id'): m for m in app.find('models')}
            states = {s.get('id'): s for s in app.find('hmiStates')}
            for st in app.find('hmiStates'):
                for c in st.find('components'):
                    if c.tag not in ('checkbox', 'radiobutton', 'button') or st.get('id') == '50':
                        continue
                    pv = models.get(c.get('previewModel'))
                    self.assertIsNotNone(pv, '%s: %s %s' % (f, c.tag, c.get('id')))
                    self.assertEqual(pv.tag, 'raPreviewModel')
                    page = states[pv.get('previewState')]
                    self.assertEqual([x.tag for x in page.find('components')], ['label'])

    def test_korean_texts_for_a_korean_head_unit_only(self):
        # v1.9.09: ko-KR.txt and ko.txt in Korean (every id there), every other language in English
        import zipfile
        with tempfile.TemporaryDirectory() as d:
            out = Path(d, 't.zip')
            subprocess.run([sys.executable, '-I', str(ROOT / 'src' / 'texts.py'), str(out)], check=True)
            z = zipfile.ZipFile(out)
            en = dict(l.split('=', 1) for l in z.read('en-US.txt').decode().splitlines())
            for k in ('ko-KR.txt', 'ko.txt'):
                ko = dict(l.split('=', 1) for l in z.read(k).decode().splitlines())
                self.assertEqual(set(ko), set(en))
                self.assertEqual(ko['1'], 'CarPlay 고급 설정')
                self.assertEqual(ko['33'], '디버그 로그')
            self.assertEqual(en['33'], 'Debug log')
            self.assertEqual(z.read('de.txt'), z.read('en-US.txt'))

    def test_hud_reads_the_same_words(self):
        hud = (ROOT / 'src' / 'hud.h').read_text()
        rc = hud[hud.index('void readCar() {'):]
        rc = rc[:rc.index('\n}\n')]
        for w in ('6wb_hud', '6wb', '6wa', 'mini_hud', 'mini'):
            self.assertIn('wordIs(w, "%s")' % w, rc)
        self.assertLess(rc.index('"6wb_hud"'), rc.index('"6wb")'))   # the longer word first (wordIs matches a prefix)
        self.assertLess(rc.index('"mini_hud"'), rc.index('"mini")'))

    def test_setup_rows(self):  # CPA_own v1.5
        for f in ('CarPlayMenu.xml', 'CarPlayMenu-hud.xml'):
            app = app_of(ROOT / 'plugin' / f)
            rows = [(c.tag, c.get('action'), c.get('model')) for c in app.find("hmiStates/hmiState[@id='159']/components")]
            self.assertEqual(rows, [('button', '120', '205'), ('label', None, '304'), ('checkbox', '230', '231'),
                                    ('checkbox', '234', '235'), ('checkbox', '238', '239'), ('checkbox', '242', '243'),
                                    ('checkbox', '470', '471'),  # v1.9.16; v1.9.18: the night colours' button 480 out
                                    ('separator', None, None), ('checkbox', '147', '148')],
                             f)  # v1.8.03: the four options; v1.9.09: the "Display" header, one Debug log row

    def test_folder_buttons_have_arrows(self):  # v1.5.02: "> Name" on the button, the page's title without it
        app = app_of(ROOT / 'plugin' / 'CarPlayMenu.xml')
        tid = {int(m.get('id')): int(m.get('textId')) for m in app.find('models') if m.get('textId')}
        texts = {}
        exec(compile((ROOT / 'src' / 'texts.py').read_text().split('LANGS')[0], 'texts', 'exec'), texts)
        T = texts['TEXTS']
        for st in app.find('hmiStates'):
            for c in st.find('components'):
                if c.tag != 'button' or c.get('action') == '9':
                    continue
                target = app.find("actions/hmiAction[@id='%s']" % c.get('action')).get('target')
                page = app.find("hmiStates/hmiState[@id='%s']" % target)
                title = T[tid[int(page.get('textModel'))]]
                self.assertEqual(T[tid[int(c.get('model'))]], '> ' + title, c.get('id'))
                self.assertFalse(title.startswith('>'), title)
        cpm = (ROOT / 'src' / 'cpm.cpp').read_text()
        self.assertNotIn('"hud_lane_row", 175', cpm)                          # v1.5: the lane row taken out
        for f in ('CarPlayMenu.xml', 'CarPlayMenu-hud.xml'):                  # v1.5: the test builds' Tests folder too
            x = (ROOT / 'plugin' / f).read_text()
            for gone in ('action="175"', 'action="181"', 'action="183"', 'action="186"', 'action="189"', 'id="180"'):
                self.assertNotIn(gone, x, f)


if __name__ == '__main__':
    unittest.main()
