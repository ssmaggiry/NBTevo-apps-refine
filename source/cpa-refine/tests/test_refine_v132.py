"""CPA Refine 1.3.2_Test: the safe-drive HUD widget's pieces that run on a computer.
- boot.sh starts the widget's keeper (libcpprobe.so CPM_WIDGET=1) once a boot, never twice; in safe mode for the menu's USB rows only (CPM_WIDGET=2, 1.4.3_Test)
- the menu XML has the HUD WIDGET page with its two rows (1.3.3_Test: four before), and cpm.cpp a row for each
- the widget's song screen (src/widget_render.hpp) draws: the cover or the note, the title, the bar, the time
- every buffer handed to spawn() is 8-byte aligned (tools/check_align.py on the built plugin)
- nothing of the ducking hunt or of 1.3.0 / 1.3.1_Test's daemon is left"""
import os
import shutil
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
KSH = shutil.which('ksh')
CXX = shutil.which('g++') or shutil.which('clang++')


@unittest.skipUnless(KSH, 'no ksh')
class WidgetKeeper(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.d = self.tmp / 'carplaymenu'
        self.pl = self.tmp / 'Plugins/CarPlayMenu'
        self.d.mkdir()
        self.pl.mkdir(parents=True)
        (self.pl / 'CarPlayMenu.manifest').write_text('m')
        (self.pl / 'libcpprobe.so').write_text('x')
        self.log = self.tmp / 'log'
        self.runs = self.tmp / 'runs'
        host = self.tmp / 'host'  # stands in for /bin/cat with libcpprobe.so: notes its run and its environment, then ends
        host.write_text(f'#!/bin/sh\necho "$CPM_WIDGET $LD_PRELOAD" >> {self.runs}\nsleep 30\n')
        host.chmod(0o755)
        self.env = dict(os.environ, CPM_DIR=str(self.d), CPM_PLUGIN_DIR=str(self.pl), CPM_LOG=str(self.log), CPM_WIDGET_TEST='1',
                        CPM_PROBE_HOST=str(host), CPM_WPID=str(self.tmp / 'wpid'))

    def tearDown(self):
        try:
            pid = int((self.tmp / 'wpid').read_text())
            subprocess.run(['pkill', '-P', str(pid)], check=False)
            os.kill(pid, 9)
        except Exception:
            pass
        subprocess.run(['pkill', '-f', str(self.tmp / 'host')], check=False)
        shutil.rmtree(self.tmp, ignore_errors=True)

    def boot(self):
        subprocess.run([KSH, str(ROOT / 'plugin/boot.sh')], env=self.env, check=True)

    def wait_runs(self, n):
        for _ in range(40):
            if self.runs.exists() and len(self.runs.read_text().splitlines()) >= n:
                return True
            time.sleep(0.05)
        return False

    def test_started_once_with_the_widget_switch(self):
        self.boot()
        self.assertTrue(self.wait_runs(1))
        line = self.runs.read_text().splitlines()[0]
        self.assertEqual(line, f'1 {self.pl}/libcpprobe.so')
        self.assertIn('HUD widget started', self.log.read_text())
        self.boot()  # a second run in the same boot: the keeper is alive, not started again
        time.sleep(0.3)
        self.assertEqual(len(self.runs.read_text().splitlines()), 1)
        self.assertIn('already running', self.log.read_text())

    def test_safe_mode_usb_rows_only(self):
        (self.d / 'safe_mode').write_text('1')
        self.boot()
        self.assertTrue(self.wait_runs(1))
        self.assertEqual(self.runs.read_text().splitlines()[0], f'2 {self.pl}/libcpprobe.so')
        self.assertIn(', USB rows only', self.log.read_text())
        self.assertIn('no HUD widget', self.log.read_text())


class MenuRows(unittest.TestCase):
    def test_widget_page(self):
        out = Path(tempfile.mkdtemp()) / 'm.xml'
        subprocess.run(['python3', str(ROOT / 'tools/refine_menu.py'), str(out)], check=True)
        x = out.read_text()
        for t in ('text="곡 정보"', 'text="시프트 인디케이터"', 'id="711"', 'action="710"'):  # 1.4.1_Test: one of three
            self.assertIn(t, x)
        for t in ('재생 시간', '단계별', 'action="698"', 'action="702"'):  # 1.3.3_Test: out
            self.assertNotIn(t, x)
        c = (ROOT / 'src/cpm.cpp').read_text()
        for f in ('{ 690, 691, "off" }', '{ 694, 695, "song" }'):
            self.assertIn(f, c)
        for f in ('hud_widget_time_off', 'hud_widget_test', 'onWTime', 'onWTest'):
            self.assertNotIn(f, c)


@unittest.skipUnless(CXX, 'no C++ compiler')
class SongScreen(unittest.TestCase):
    def test_draws(self):
        tmp = Path(tempfile.mkdtemp())
        src = tmp / 't.cpp'
        src.write_text(r'''
#include <stdio.h>
#include "widget_render.hpp"
using namespace cpw;
static uint8_t img[kH * kW * 4], cov[kCover * kCover * 3];
static int lit(int x0, int y0, int x1, int y1) { int n = 0; for (int y = y0; y < y1; y++) for (int x = x0; x < x1; x++) n += img[(y * kW + x) * 4 + 1] > 128; return n; }
int main() {
  for (int i = 0; i < kCover * kCover * 3; i++) cov[i] = 200;
  WidgetView v; v.init(); v.cover = cov; v.dur_ms = 200000; v.pos_ms = 100000;
  snprintf(v.title, sizeof v.title, "%s", "흔들리는 꽃들 속에서 네 샴푸향이 느껴진거야");
  snprintf(v.artist, sizeof v.artist, "%s", "장범준");
  compose(img, kW, kH, kW * 4, v);
  int bar_left = lit(kBarX0 + 4, kBarY, kBarX0 + 60, kBarY + kBarH), bar_right = lit(kBarX1 - 60, kBarY, kBarX1 - 4, kBarY + kBarH);
  int cover = lit(kCoverX + 10, kCoverY + 10, kCoverX + 70, kCoverY + 70), title = lit(kTextX, kCoverY, kRight, kCoverY + 60);
  v.dur_ms = 0; compose(img, kW, kH, kW * 4, v);
  int nobar = lit(kBarX0, kBarY, kBarX1, kBarY + kBarH);
  printf("%d %d %d %d %d\n", bar_left, bar_right, cover, title, nobar);
}''')
        exe = tmp / 't'
        subprocess.run([CXX, '-O1', '-w', '-I', str(ROOT / 'src'), str(src), '-o', str(exe)], check=True)
        bl, br, cover, title, nobar = map(int, subprocess.run([str(exe)], capture_output=True, text=True).stdout.split())
        self.assertGreater(bl, 100)   # played half of the bar white
        self.assertEqual(br, 0)       # the rest dark
        self.assertGreater(cover, 3000)
        self.assertGreater(title, 300)
        self.assertEqual(nobar, 0)    # length unknown: no bar


class Leftovers(unittest.TestCase):
    def test_no_ducking_hunt_no_daemon(self):
        for f in ('src/rgkombi.cpp', 'src/rghook.c', 'plugin/usb.sh', 'plugin/boot.sh', 'src/probe.cpp'):
            t = (ROOT / f).read_text()
            for bad in ('audio123', 'audioLine', 'ioamp', 'np123', 'libcphg', 'CPHG_RUN', 'ifconfig', 'hgdemo'):
                self.assertNotIn(bad, t, f'{bad} in {f}')
        self.assertFalse((ROOT / 'plugin/libcphg.so').exists())
        self.assertFalse((ROOT / 'hg').exists())

    def test_aligned(self):
        r = subprocess.run(['python3', str(ROOT / 'tools/check_align.py')], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)


if __name__ == '__main__':
    unittest.main()


class CoverDecode(unittest.TestCase):
    """src/widget_cover.c on the computer (the system's libc): a JPEG and a PNG as the iPhone sends them become 80 x 80 RGB"""
    def test_jpeg_png(self):
        try:
            from PIL import Image
        except ImportError:
            self.skipTest('no Pillow')
        cc = shutil.which('gcc') or shutil.which('clang')
        tmp = Path(tempfile.mkdtemp())
        (tmp / 'm.c').write_text(r'''
#include <stdio.h>
int cpw_cover_load(const char *, unsigned char *);
int main(int c, char **v) { static unsigned char o[80 * 80 * 3]; int ok = cpw_cover_load(v[1], o);
  printf("%d %d %d %d\n", ok, o[0], o[(40 * 80 + 40) * 3 + 2], o[(79 * 80 + 79) * 3 + 1]); return 0; }''')
        exe = tmp / 'm'
        subprocess.run([cc, '-O1', '-w', '-fvisibility=default', '-Dvisibility(x)=used', '-I', str(ROOT / 'src'),
                        str(ROOT / 'src/widget_cover.c'), str(tmp / 'm.c'), '-o', str(exe)], check=True)
        im = Image.new('RGB', (600, 500), (250, 10, 10))
        im.paste((10, 10, 250), (250, 200, 350, 300))   # blue in the middle
        for fmt in ('JPEG', 'PNG'):
            p = tmp / ('c.' + fmt.lower())
            im.save(p, fmt)
            ok, r0, b_mid, g_end = map(int, subprocess.run([str(exe), str(p)], capture_output=True, text=True).stdout.split())
            self.assertEqual(ok, 1, fmt)
            self.assertGreater(r0, 200, fmt)      # the corner red
            self.assertGreater(b_mid, 150, fmt)   # the middle blue
        (tmp / 'bad').write_bytes(b'not a picture')
        self.assertEqual(subprocess.run([str(exe), str(tmp / 'bad')], capture_output=True, text=True).stdout.split()[0], '0')
