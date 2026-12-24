"""CPA Refine 1.3.3_Test (the car, 2026-12-20): the widget's changes that run on a computer.
- the artist in Bold 15, white; no time played on the song screen
- a title without Korean breaks at a space ("Madeleine / Love"), one with Korean fills its lines, a word longer than a line breaks inside
- widget.h: no staged test, no time switch; a new song waits for its cover; nothing posted while the instrument display has the
  picture; a line a minute; the log's time before the clock is set is the time since boot
- usb.sh: a watchdog report without a date is copied once as cpa_watchdog_<file>.log (1.3.2_Test: menu_now, every time)"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CXX = shutil.which('g++') or shutil.which('clang++')


@unittest.skipUnless(CXX, 'no C++ compiler')
class Wrap(unittest.TestCase):
    def lines(self, title):
        tmp = Path(tempfile.mkdtemp())
        src = tmp / 't.cpp'
        src.write_text(r'''
#include <stdio.h>
#include "widget_render.hpp"
using namespace cpw;
int main(int argc, char** argv) {
  static uint32_t t[160];
  unsigned n = utf8Decode(argv[1], t, 160), st[2], en[2];
  bool dots = false;
  int k = wrapTitle(kFontTitle, t, n, kRight - kTextX, st, en, &dots);
  for (int i = 0; i < k; i++) {
    for (unsigned j = st[i]; j < en[i]; j++) { uint32_t c = t[j];
      if (c < 0x80) putchar((int)c); else if (c < 0x800) { putchar(0xc0 | c >> 6); putchar(0x80 | (c & 63)); }
      else { putchar(0xe0 | c >> 12); putchar(0x80 | (c >> 6 & 63)); putchar(0x80 | (c & 63)); } }
    putchar('|');
  }
  printf("%d\n", dots ? 1 : 0);
}''')
        exe = tmp / 't'
        subprocess.run([CXX, '-O1', '-w', '-I', str(ROOT / 'src'), str(src), '-o', str(exe)], check=True)
        return subprocess.run([str(exe), title], capture_output=True, text=True).stdout.strip()

    def test_english_breaks_at_space(self):
        self.assertEqual(self.lines('Madeleine Love'), 'Madeleine|Love|0')
        self.assertEqual(self.lines('Something Good'), 'Something|Good|0')
        out = self.lines("Don't Stop Me Now (Remastered 2011)")
        self.assertTrue(out.startswith("Don't Stop Me|Now"), out)
        self.assertTrue(out.endswith('|1'), out)

    def test_long_word_breaks_inside(self):
        out = self.lines('Supercalifragilisticexpialidocious')
        self.assertTrue(out.startswith('Supercalifrag|'), out)

    def test_korean_fills(self):
        self.assertTrue(self.lines('흔들리는 꽃들 속에서 네 샴푸향이 느껴진거야').startswith('흔들리는 꽃들 속|'))


class Source(unittest.TestCase):
    def test_artist_font_and_colour(self):
        a = (ROOT / 'tools/widget_assets.py').read_text()
        self.assertIn("('Small', 'Bold', 15)", a)
        h = (ROOT / 'src/widget_assets.h').read_text()[:4000000]
        self.assertIn('kFontSmall = { kGlyphSmall, 2571, kBitsSmall, 18, 5 }', h)
        r = (ROOT / 'src/widget_render.hpp').read_text()
        self.assertIn('c.text(kFontSmall, a, an, kTextX, kSmallBase, white)', r)
        self.assertNotIn('kSmallBase, grey', r)

    def test_widget_loop(self):
        w = (ROOT / 'src/widget.h').read_text()
        for gone in ('hud_widget_time_off', 'hud_widget_test', 'widget_stage', 'limitMs', 'openMs'):
            self.assertNotIn(gone, w)
        self.assertIn('v.show_time = false', w)
        self.assertIn('bool coverWait = ', w)  # 1.3.4_Test: 3 s (test_refine_v134)
        self.assertIn('if (!(changed && coverWait)', w)  # 1.3.6_Test: parked on the instrument display (test_widget_loop.py)
        self.assertIn('pictures posted in the last minute', w)
        self.assertIn('boot+%u.%03us ', w)


class UsbNames(unittest.TestCase):
    def test_watchdog_once(self):
        u = (ROOT / 'plugin/usb.sh').read_text()
        self.assertIn('b="cpa_watchdog_${f##*/}.log"', u)
        self.assertIn('*widget*) k=widget ;;', u)


if __name__ == '__main__':
    unittest.main()
