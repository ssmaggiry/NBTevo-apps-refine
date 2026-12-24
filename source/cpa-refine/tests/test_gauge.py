"""CPA Refine 1.4.1_Test: the RPM screen (Sport, or always).

- the screen (src/widget_gauge.hpp) drawn on the PC: the lights, the moving bar (soft end, gliding), the numbers;
- the widget (src/widget.h), the plugin's CDS record (src/cpm.cpp), the menu rows, the installer's file list.
"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which('gcc') or shutil.which('clang')
CXX = shutil.which('g++') or shutil.which('clang++')


@unittest.skipUnless(CXX, 'no C++ compiler')
class Screen(unittest.TestCase):
    def render(self, rpm, gear, flash=1, pics=False, bar=None):
        tmp = Path(tempfile.mkdtemp())
        src = tmp / 't.cpp'
        src.write_text(r'''
#include <stdio.h>
#include <stdlib.h>
#include "widget_gauge.hpp"
int main(int c, char** v) {
    static uint8_t b[277 * 160 * 4], bar[277 * 160 * 4];
    cpg::GaugeView g;
    g.rpm = atoi(v[1]); g.gear = atoi(v[2]); g.flashOn = atoi(v[3]); g.shift[0] = 5000; g.shift[1] = 6600; g.red = 7000;
    g.hold = getenv("HOLD") != 0; g.bar = 0; g.bar16 = atoi(v[4]);
    if (c > 5) {  // the plugin's PNG picture, as raw RGBA
        FILE* f = fopen(v[5], "rb"); fread(bar, 1, sizeof bar, f); fclose(f);
        g.bar = bar;
    }
    cpg::compose(b, g);
    fwrite(b, 1, sizeof b, stdout);
    return 0;
}
''')
        exe = tmp / 't'
        subprocess.run([CXX, '-O1', f'-I{ROOT / "src"}', str(src), '-o', str(exe)], check=True)
        args = [str(exe), str(rpm), str(gear), str(flash), str(rpm * 16 if bar is None else bar)]
        if pics:
            from PIL import Image
            (tmp / 'bar').write_bytes(Image.open(ROOT / 'plugin/gauge_bar.png').convert('RGBA').tobytes())
            args.append(str(tmp / 'bar'))
        out = subprocess.run(args, capture_output=True, check=True).stdout
        shutil.rmtree(tmp, ignore_errors=True)
        return out

    @staticmethod
    def px(b, x, y):
        o = (y * 277 + x) * 4
        return b[o + 2], b[o + 1], b[o]  # RGB from BGRA

    def test_lever_letters(self):
        """1.4.3_Test (the owner): P, R and N in the gear's place; CDS 3 P, 2 R, 1 N, 5..12 the gears, anything else '-'"""
        src = (ROOT / 'src/widget_gauge.hpp').read_text()
        fn = src[src.index('inline int gearView'):]
        tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, tmp, True)
        (tmp / 'g.cpp').write_text('#include <stdio.h>\n' + fn[:fn.index('\n}\n') + 3] +
                                   'int main() { for (int i = -1; i < 17; i++) printf("%d ", gearView(i)); }\n')
        subprocess.run([CXX, str(tmp / 'g.cpp'), '-o', str(tmp / 'g')], check=True)
        out = subprocess.run([str(tmp / 'g')], capture_output=True, text=True, check=True).stdout.split()
        self.assertEqual([int(v) for v in out], [0, 0, 11, 10, 9, 0, 1, 2, 3, 4, 5, 6, 7, 8, 0, 0, 0, 0])
        self.assertEqual(len({self.render(700, g) for g in range(12)}), 12)
        self.assertIn('gearIs = cpg::gearView(gauge.gear)', (ROOT / 'src/widget.h').read_text())
        b = self.render(700, 9)                                    # P: the left stroke all the way down, nothing at the lower right
        self.assertGreater(self.px(b, 227, 129)[0], 200)
        self.assertEqual(self.px(b, 245, 127), (0, 0, 0))
        self.assertGreater(self.px(self.render(700, 10), 244, 129)[0], 100)  # R: its leg there
        self.assertGreater(self.px(self.render(700, 11), 246, 115)[0], 200)  # N: the right stroke

    def test_png_picture(self):
        # plugin/gauge_bar.png: the same screen as with the built-in gauge
        try:
            import PIL  # noqa: F401
        except ImportError:
            self.skipTest('no Pillow')
        for rpm in (0, 1200, 2500, 5500, 7600):
            a, p = self.render(rpm, 3), self.render(rpm, 3, pics=True)
            self.assertLess(max(abs(x - y) for x, y in zip(a, p)), 3, rpm)

    def test_bar_end(self):
        """1.4.1_Test: the end is soft and moves in parts of a pixel; the number and the lights do not wait for the bar"""
        b = self.render(5500, 4)
        self.assertEqual(self.px(b, 163, 78), (235, 80, 50))  # 5500 rpm: x 165.25, the last 4 px red
        self.assertEqual(self.px(b, 153, 78), (255, 255, 255))
        reds = [self.px(self.render(5500, 4, bar=r * 16), 165, 78)[0] for r in range(5440, 5521, 8)]
        self.assertEqual(reds, sorted(reds))
        self.assertGreater(len(set(reds)), 4)
        late = self.render(5500, 4, bar=3000 * 16)  # the bar still on its way
        self.assertEqual(self.px(late, 138, 78), (0, 0, 0))
        box = [(y * 277 + x) * 4 for y in range(95, 140) for x in range(277)]
        self.assertEqual([b[o] for o in box], [late[o] for o in box])
        self.assertEqual(self.px(late, 32, 28), self.px(b, 32, 28))

    def test_ease(self):
        tmp = Path(tempfile.mkdtemp())
        (tmp / 'e.cpp').write_text('''#include <stdio.h>
#include "widget_gauge.hpp"
int main() { int b = 0; for (int i = 0; i < 25; i++) { b = cpg::easeBar(b, 6000, 40); printf("%d ", b); }
  for (int i = 0; i < 25; i++) { b = cpg::easeBar(b, -1, 40); printf("%d ", b); } }''')
        subprocess.run([CXX, f'-I{ROOT / "src"}', str(tmp / 'e.cpp'), '-o', str(tmp / 'e')], check=True)
        v = [int(x) for x in subprocess.run([str(tmp / 'e')], capture_output=True, text=True).stdout.split()]
        self.assertEqual(v[:25], sorted(v[:25]))
        self.assertEqual((v[24], v[-1]), (6000 * 16, 0))
        self.assertGreater(v[5], 5500 * 16)  # there within a quarter of a second

    def test_track(self):
        """1.4.4_Test (the owner's drive): the RPM carried on between two values, the blinking off at an upshift and while it falls.
        1.4.6: the car says the new gear 0.5 s before the RPM falls: the blinking goes on, without a gap, until the fall"""
        tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, tmp, True)
        (tmp / 'k.cpp').write_text(r'''#include <stdio.h>
#include "widget_gauge.hpp"
int main() {  // 3rd at 1 rpm/ms to 6900, the gear 4 from 500 ms, the shift at 1000 ms: 250 ms down to 5464 (over the blinking's 5100), then up 0.7 rpm/ms
  cpg::RpmTrack k; k.reset(); int v = -1; unsigned at = 0;
  for (unsigned ms = 0; ms < 5000; ms += 10) {
    int r = ms < 1000 ? 5900 + (int)ms : ms < 1250 ? 6900 - (int)(ms - 1000) * 1436 / 250 : 5464 + (int)(ms - 1250) * 7 / 10;
    if (ms % 100 == 30) { v = r; at = 70000 + ms; }
    bool up = k.feed(70000 + ms, at, v, ms < 500 ? 3 : 4);
    printf("%u %d %d %d %d\n", ms, r, k.shown(70000 + ms), k.shown(70000 + ms) >= 5100 && !k.hold(), up);
  }
}''')
        subprocess.run([CXX, '-w', f'-I{ROOT / "src"}', str(tmp / 'k.cpp'), '-o', str(tmp / 'k')], check=True)
        rows = [tuple(map(int, l.split())) for l in subprocess.run([str(tmp / 'k')], capture_output=True, text=True, check=True).stdout.splitlines()]
        blink = {ms: b for ms, _, _, b, _ in rows}
        self.assertTrue(all(blink[ms] for ms in range(200, 1000, 10)))
        self.assertFalse(any(blink[ms] for ms in range(1040, 1400, 10)))  # off with the fall's first value, though still over 5100
        self.assertTrue(blink[1700])                                      # climbing in 4th: again
        self.assertEqual([ms for ms, *_, up in rows if up], [500])
        self.assertLess(max(abs(s - r) for ms, r, s, _, _ in rows if 200 <= ms < 1000), 100)  # steady climb: with the engine, not behind
        self.assertLess(max(abs(s - r) for ms, r, s, _, _ in rows if ms > 1500), 100)
        hold = lambda: self.render(6800, 4)
        os.environ['HOLD'] = '1'
        self.addCleanup(os.environ.pop, 'HOLD', None)
        b = hold()
        self.assertEqual(self.px(b, 32, 28), (60, 220, 90))               # held: the lights lit in their colours, not blinking
        self.assertEqual(self.px(b, 32 + 9 * 23 + 4, 28), (235, 80, 50))

    def test_lights(self):
        # light centres: x 32 + 23.5 i, y 28
        b = self.render(2500, 3)
        self.assertEqual(self.px(b, 32, 28), (45, 45, 45))
        b = self.render(5300, 4)  # 5000 + 1600 i / 9: lights 0..1 at 5300
        self.assertEqual(self.px(b, 32, 28), (60, 220, 90))
        self.assertEqual(self.px(b, 55, 28), (60, 220, 90))
        self.assertEqual(self.px(b, 79, 28), (45, 45, 45))
        b = self.render(6500, 5)
        self.assertEqual(self.px(b, 32 + 5 * 23, 28), (255, 200, 40))  # 4 .. 6 yellow
        self.assertEqual(self.px(b, 32 + 8 * 23 + 4, 28), (235, 80, 50))  # 7 .. 9 red
        self.assertEqual(self.px(b, 32 + 9 * 23 + 4, 28), (45, 45, 45))
        on, off = self.render(6800, 5, 1), self.render(6800, 5, 0)
        self.assertEqual(self.px(on, 32, 28), (235, 80, 50))
        self.assertEqual(self.px(off, 32, 28), (45, 45, 45))

    def test_bar_fills(self):
        # the flat part at y 77: 2000 rpm at x ~58, 8000 at 244
        b = self.render(5000, 4)
        self.assertEqual(self.px(b, 138, 78), (255, 255, 255))
        self.assertEqual(self.px(b, 188, 78), (0, 0, 0))
        b = self.render(900, 0)
        self.assertEqual(self.px(b, 138, 78), (0, 0, 0))
        # the numbers are drawn (white pixels in the RPM's and the gear's boxes)
        b = self.render(2500, 3)
        self.assertTrue(any(self.px(b, x, y)[0] > 200 for x in range(51, 118) for y in range(109, 131)))
        self.assertTrue(any(self.px(b, x, y)[0] > 200 for x in range(227, 250) for y in range(102, 132)))
        # 1.4.2_Test (the owner: the gear's digit at the clipped corner): every gear at least 10 px inside the HUD's safe area's right edge
        # and 5 px above its lower one (tools/hudarea.py: x 15 .. 262, y 10 .. 138)
        for gear in range(1, 12):
            g = self.render(7600, gear)
            self.assertFalse(any(g[(y * 277 + x) * 4 + 2] for y in range(45, 160) for x in range(277) if x > 252 or y > 133), gear)
        self.assertFalse(any(b[(y * 277 + x) * 4 + 2] for y in range(145, 160) for x in range(277)))


class Wiring(unittest.TestCase):
    def test_widget(self):
        w = (ROOT / 'src/widget.h').read_text()
        for t in ('#include "widget_gauge.hpp"', 'cfgHas("hud_widget_rpm")', '!cfgHas("hud_sport_rpm_off")', 'kGaugeWant', 'readGauge(gfresh)', 'gauge.mode >= 1 && gauge.mode <= 3',
                  'cfgNum("hud_gauge_fps", 25, 30)', '1000u / gaugeFps', '((song && st.known && !route) || gaugeShow)'):
            self.assertIn(t, w)

    def test_menu(self):
        out = Path(tempfile.mkdtemp()) / 'm.xml'
        subprocess.run(['python3', str(ROOT / 'tools/refine_menu.py'), str(out)], check=True)
        x = out.read_text()
        for gone in ('action="704"', 'action="743"', 'HUD 위젯 켜기', 'action="750"'):
            self.assertNotIn(gone, x)
        for t in ('<checkbox action="690" id="692" model="691" text="OFF" />', '<checkbox action="694" id="696" model="695" text="곡 정보" />',
                  '<checkbox action="772" id="776" model="773" text="시프트 인디케이터" />',
                  '<button action="740" id="742" text="Red Zone Setting" />', '<hmiAction id="740" target="741" />',
                  '<checkbox action="774" id="777" model="775" text="스포츠 모드 시 인디케이터" />',
                  '<checkbox action="780" id="782" model="781" text="스포츠 모드 시 인디케이터" />',
                  '<checkbox action="744" id="762" model="753" text="4500 rpm" />',
                  '<checkbox action="749" id="767" model="758" text="7000 rpm" />', '<label id="770" model="771" />'):
            self.assertIn(t, x)
        import re
        ids = re.findall(r' id="(\d+)"', x)
        self.assertEqual(len(ids), len(set(ids)))
        defined = set(re.findall(r'<(?:raAction|hmiAction|combinedAction|raBoolModel|raDataModel|textIdModel) id="(\d+)"', x))
        for u in re.findall(r'<(?:checkbox|button) action="(\d+)"', x) + re.findall(r'<(?:checkbox|label)[^>]* model="(\d+)"', x):
            self.assertIn(u, defined)
        for a in (690, 694, 772, 774, 780, *range(744, 750)):
            self.assertIn(f'<raAction id="{a}" />', x)
        for m in (691, 695, 773, 775, 781, *range(753, 759)):
            self.assertIn(f'<raBoolModel id="{m}" />', x)
        self.assertIn('<raDataModel id="771" modelType="Richtext" />', x)
        c = (ROOT / 'src/cpm.cpp').read_text()
        self.assertIn('{ "hud_sport_rpm_off", 774, 775, "HUD widget: RPM gauge in Sport", true, true }', c)
        self.assertIn('{ { 690, 691, "off" }, { 694, 695, "song" }, { 772, 773, "RPM gauge" } }', c)
        self.assertIn('{ 747, 756, 6000, 5100, 3000 }', c)
        self.assertIn('{ 749, 758, 7000, 5950, 3500 } };', c)
        self.assertIn('kShift[6] = { { 744, 753, 4500, 3825, 2250 }', c)
        # 85 % and half (1.4.4_Test, the owner; 9/10 and 9/14 before) of the red zone
        for red, blink, first in re.findall(r'\{ 7\d\d, 7\d\d, (\d+), (\d+), (\d+) \}', c):
            red, blink, first = int(red), int(blink), int(first)
            if red:
                self.assertEqual(blink, red * 85 // 100)
                self.assertEqual(first, red // 2)
        self.assertIn('const unsigned kTextShift = 771;', c)
        self.assertIn('self->addHandler(kShift[k].action, d);', c)

    def test_cpm_cds(self):
        src = (ROOT / 'src' / 'cpm.cpp').read_text()
        self.assertIn('"engine.RPMSpeed", "driving.gear", "driving.mode35up", "driving.mode"', src)
        self.assertIn('"/dev/shmem/carplaymenu-cds.state"', src)
        self.assertIn('cdsStart(self);', src)
        self.assertIn('now - g_cdsWrote >= 20)', src)  # each value at once (1.4.4_Test; 100 ms before)
        self.assertIn('if (cdsWanted(now) && (g_cdsAlways ||', src)  # only while the widget wants the screen
        # 1.4.2_Test: the callback (the HMI's thread) only keeps the value; our own thread writes the record and the log
        cb = src.split('bool cdsChanged(void *obj, const void *val) {')[1].split('\n}\n')[0]
        for t in ('logLine', 'open(', 'write(', 'cdsWrite', 'cdsWanted', 'snprintf', 'usleep'):
            self.assertNotIn(t, cb)
        # 1.4.0_Test: nothing subscribed with the shift light off or in safe mode; the menu's switch subscribes at once
        start = src.split('void cdsStart(bmw::PluginApp *self) {')[1].split('\n}\n')[0]
        gate = start.index('if (g_safe || (scr != 2 && !g_options[OPT_WSPORT].on && !g_options[OPT_RSPORT].on)) {')
        self.assertLess(gate, start.index('g_cdsStarted = true;'))
        self.assertLess(gate, start.index('cdsSym('))
        self.assertLess(start.index('if (g_cdsStarted)'), gate)
        screen = src.split('bool setScreen(int k) {')[1].split('\n}\n')[0]
        self.assertLess(screen.index('flagSet(kWidgetOn, k > 0);'), screen.index('cdsStart(g_app);'))
        self.assertLess(src.index('  g_safe = flagGet(kSafeMode);'), src.index('  applyAtStart();\n  startStableTimer'))

    @unittest.skipUnless(CXX, 'no C++ compiler')
    def test_cds_step(self):
        """1.4.2_Test: values in by the callback, the record and the log out by the thread's step"""
        src = (ROOT / 'src/cpm.cpp').read_text()
        body = src[src.index('alignas(8) const char *const kCdsProps'):src.index('struct CdsDelegate {')]
        body += src[src.index('// the first number after the key'):src.index('void *cdsThread(void *) {')]
        tmp = Path(tempfile.mkdtemp())
        body = body.replace('/dev/shmem/', str(tmp) + '/')
        (tmp / 't.cpp').write_text(r"""
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <fcntl.h>
#include <unistd.h>
typedef unsigned u32; typedef unsigned short u16;
u32 T; int logs;
namespace hud { u32 nowMs() { return T; } }
void logLine(const char *s) { logs++; fprintf(stderr, "%s\\n", s); }
""".replace('\\\\n', '\\n') + body + r"""
void val(int i, int v) {
  char a[64]; u16 w[64]; snprintf(a, sizeof a, i == kCdsGear ? "{\"gear\":%d}" : "{\"v\":%d}", v);
  for (int k = 0; k < 64; k++) w[k] = a[k];
  const u16 *p = w; int l = logs; cdsChanged((void *)(long)i, &p); if (l != logs) abort();
}
void rec(const char *what) {
  char b[81] = ""; int fd = open(kCdsFile, O_RDONLY); if (fd >= 0) { read(fd, b, 80); close(fd); }
  unlink(kCdsFile); for (char *q = b; *q; q++) if (*q == 10) *q = ' '; printf("%s|%s\n", what, b);
}
void want() { FILE *f = fopen(kCdsWant, "w"); fprintf(f, "%u\n", T); fclose(f); }
int main() {
  T = 100000; cdsStep(T); rec("none");
  val(kCdsGear, 5); cdsStep(T); rec("gear");
  T += 50; val(kCdsRpm, 700); cdsStep(T); rec("unwanted");
  T += 2000; want(); g_cdsAlways = true; val(kCdsRpm, 710); cdsStep(T); rec("wanted");
  T += 50; val(kCdsRpm, 0); cdsStep(T); rec("early");
  T += 50; cdsStep(T); rec("last");
  T += 200; cdsStep(T); rec("same");
}
""")
        subprocess.run([CXX, '-w', '-std=c++14', str(tmp / 't.cpp'), '-o', str(tmp / 't')], check=True)
        out = subprocess.run([str(tmp / 't')], capture_output=True, text=True, check=True).stdout.splitlines()
        got = dict(l.split('|') for l in out)
        self.assertEqual((got['none'], got['unwanted'], got['last'], got['same']), ('', '', '', ''), out)
        self.assertIn('gear=5', got['gear'])
        self.assertIn('rpm=710', got['wanted'])
        self.assertIn('rpm=0 ', got['early'])  # the engine's stop is not lost

    @unittest.skipUnless(CXX, 'no C++ compiler')
    def test_switches_carried_over(self):
        """1.4.1_Test widgetCarry(): 1.3.4 .. 1.4.0's switches as the new rows, once"""
        src = (ROOT / 'src/cpm.cpp').read_text()
        body = src[src.index('int screenNow() {'):src.index('bool setScreen(int k) {')]
        body += src[src.index('void widgetCarry() {'):src.index('// CPA Refine 1.4.0_Test: the shift light page (741): the red zone')]
        tmp = Path(tempfile.mkdtemp())
        body = body.replace('/var/opt/hmi/data/rw/carplaymenu/', '')
        (tmp / 't.cpp').write_text(r"""
#include <stdio.h>
#include <unistd.h>
#include <sys/stat.h>
struct Option { bool on; } g_options[2];
struct Row { const char *label; } kScreen[3] = { { "off" }, { "song" }, { "RPM gauge" } };
enum { OPT_WSPORT, OPT_RSPORT };
const char *kCfgDir = ".", *kWidgetOn = "hud_widget", *kWidgetRpm = "hud_widget_rpm", *kShiftRpm = "hud_shift_rpm";
bool flagGet(const char *p) { return !access(p, F_OK); }
void flagSet(const char *p, bool on) { if (on) fclose(fopen(p, "w")); else unlink(p); }
void optPath(int, char *b, unsigned n) { snprintf(b, n, "hud_sport_rpm_off"); }
void logLine(const char *) {}
""" + body + 'int main() { g_options[0].on = !flagGet("hud_sport_rpm_off"); g_options[1].on = !flagGet("hud_route_sport_off"); widgetCarry(); sportCarry(); }\n')
        subprocess.run([CXX, '-w', str(tmp / 't.cpp'), '-o', str(tmp / 't')], check=True)
        W, S, L, R = 'hud_widget', 'hud_widget_song_off', 'hud_shift_light', 'hud_shift_rpm'
        P, Q, F = 'hud_sport_rpm_off', 'hud_route_sport_off', 'widget_failed'
        for old, new in (((), ()), ((W,), (W,)), ((S,), ()), ((W, S), ()), ((W, S, L, R), (W, R)), ((W, L, R), (W, R)),
                         ((W, R), (W, R)), ((R,), (R,)),
                         ((W, P), (W, P, Q)), ((F,), (F, P, Q)), ((W, F), (W, F))):  # 1.4.5_Test sportCarry()
            d = Path(tempfile.mkdtemp())
            for f in old:
                (d / f).write_text('1')
            subprocess.run([str(tmp / 't')], cwd=d, check=True)
            self.assertEqual({p.name for p in d.iterdir()}, {*new, 'hud_menu_v3', 'hud_menu_v4'}, old)
            (d / S).write_text('1')  # only once
            subprocess.run([str(tmp / 't')], cwd=d, check=True)
            self.assertTrue((d / S).exists())

    @unittest.skipUnless(CXX, 'no C++ compiler')
    def test_shift_file(self):
        """1.4.4_Test readShift(): a menu file of 1.4.3 and before gets the new first light, the owner's own numbers stay"""
        src = (ROOT / 'src/widget.h').read_text()
        body = src[src.index('void readShift(u32 *s) {'):src.index('// 1.4.4_Test: each upshift in the log')]
        tmp = Path(tempfile.mkdtemp())
        self.addCleanup(shutil.rmtree, tmp, True)
        (tmp / 't.cpp').write_text('''#include <stdio.h>
#include <stdlib.h>
#include <string.h>
typedef unsigned u32;
const char *g; int toInt(const char *s) { return atoi(s); }
void cfgPath(char *, unsigned, const char *) {}
int readFile(const char *, char *b, unsigned) { strcpy(b, g); return strlen(b); }
''' + body + 'int main(int c, char **v) { for (int i = 1; i < c; i++) { u32 s[3]; g = v[i]; readShift(s); printf("%u %u %u,", s[0], s[1], s[2]); } }')
        subprocess.run([CXX, '-w', str(tmp / 't.cpp'), '-o', str(tmp / 't')], check=True)
        old = ['2900 4050 4500', '3200 4500 5000', '3550 4950 5500', '3850 5400 6000', '4200 5850 6500', '4500 6300 7000', '3000 5400 6000',
               '3000 5100 6000', '4000 5400 6000', '4200 5850', '']
        out = subprocess.run([str(tmp / 't'), *old], capture_output=True, text=True, check=True).stdout.split(',')[:-1]
        self.assertEqual(out, ['2250 3825 4500', '2500 4250 5000', '2750 4675 5500', '3000 5100 6000', '3250 5525 6500', '3500 5950 7000',
                               '3000 5100 6000', '3000 5100 6000', '4000 5400 6000', '4200 5850 6350', '3250 5525 6500'])

    def test_shift_default(self):
        w = (ROOT / 'src/widget.h').read_text()
        self.assertIn('s[0] = 3250;', w)
        self.assertIn('s[1] = 5525;', w)
        self.assertIn('s[2] = 6500;', w)
        self.assertIn('gv.red = shiftRpm[2];', w)
        self.assertIn('a >= 1000 && a <= 9000 && c > a', w)

    def test_boot_and_package(self):
        # 1.4.1_Test: the RPM worker of 1.4.0_Test is gone (it died twice in the car before two resets)
        self.assertNotIn('CPM_GAUGE', (ROOT / 'plugin/boot.sh').read_text())
        files = [l for l in (ROOT / 'carplay-advanced.sh').read_text().splitlines() if l.startswith('FILES_HUD=')][0]
        self.assertIn('gauge_bar.png', files)
        self.assertNotIn('libcpgauge.so', files)
        self.assertFalse((ROOT / 'plugin/libcpgauge.so').exists())


if __name__ == '__main__':
    unittest.main()
