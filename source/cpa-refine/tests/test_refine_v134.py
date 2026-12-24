"""CPA Refine 1.3.4_Test (the car, 2026-12-20): the changes that run on a computer.
- rghook.c: every cover id a song names counts; its first picture goes to carplaymenu-cover.img (shown), its second to cover2.img
  (used only if the first does not decode), more are not used; a cover named by no id of this song is not used
- rgkombi.cpp: cover= and cover2= in the widget's state file; the guidance gap 5 s
- widget.h: the song info switch, the second picture only after the first failed, 3 s wait, 2 s after a route, the log's title
  never cut inside a UTF-8 character
- the menu: HUD 경로 표시 page (HUD 길 안내, 도로명에 곡목 표시), HUD에 곡 정보 표시, one empty line on the main page"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

try:
    import test_rghook_lanes as lanes
except ImportError:
    import tests.test_rghook_lanes as lanes

ROOT = Path(__file__).resolve().parents[1]
CXX = shutil.which('g++') or shutil.which('clang++')

# 0xC0 <id><bytes>: np_cover_done(id, bytes) as a finished file transfer; after every message: the song's cover numbers
COVER_HARNESS = lanes.HARNESS.replace('    on_rg((u32)strtol(argv[i], 0, 16), b, n);', '''    u32 mid = (u32)strtol(argv[i], 0, 16);
    if (mid == 0x5001) on_np(b, n);
    else if (mid == 0xC0) printf("USE %s\\n", np_cover_done(b[0], b + 1, n - 1));
    else if (mid == 0xC1) np_ft_in(b, n, (u32)i);
    else on_rg(mid, b, n);
    struct rg_np o; memset(&o, 0, sizeof o); rg_np_get(&o);
    printf("NP %d %d\\n", o.cover, o.cover2);''')

JPEG = b'\xff\xd8\xff\xe0first'
JPEG2 = b'\xff\xd8\xff\xe0second'


def np_msg(title=None, art=None):
    inner = b''
    if title is not None:
        inner += lanes.tlv(1, title.encode() + b'\0')
    if art is not None:
        inner += lanes.tlv(26, bytes([art]))
    return lanes.tlv(0, lanes.tlv(0, b'\0' * 8) + inner)


@unittest.skipUnless(shutil.which('clang'), 'clang not found')
class Covers(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(prefix='rghook-v134-')
        d = Path(cls.tmp.name)
        (d / 'h.c').write_text(COVER_HARNESS)
        cls.exe = d / 'h'
        subprocess.run(['clang', '-w', '-I', str(ROOT / 'src'), '-o', str(cls.exe), str(d / 'h.c')], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_msgs(self, *msgs):
        d = Path(self.tmp.name)
        for f in ('c1', 'c2'):
            if (d / f).exists():
                (d / f).unlink()
        args = [str(self.exe)]
        for mid, payload in msgs:
            args += ['%x' % mid, payload.hex()]
        r = subprocess.run(args, check=True, capture_output=True, text=True,
                           env=dict(os.environ, RGHOOK_PPS=str(d / 'pps'), RGHOOK_CFG=str(d),
                                    RGHOOK_COVER=str(d / 'c1'), RGHOOK_COVER2=str(d / 'c2')))
        lines = [l for l in r.stdout.splitlines() if l.startswith(('NP', 'USE'))]
        return lines, (d / 'c1').read_bytes() if (d / 'c1').exists() else b'', (d / 'c2').read_bytes() if (d / 'c2').exists() else b''

    def test_first_shown_second_kept(self):
        """the car: the title, id 0x82, its picture, then id 0x83 and its picture: the first is shown at once and stays"""
        out, c1, c2 = self.run_msgs((0x5001, np_msg(title='Song A')), (0x5001, np_msg(art=0x82)), (0xC0, bytes([0x82]) + JPEG),
                                    (0x5001, np_msg(art=0x83)), (0xC0, bytes([0x83]) + JPEG2), (0xC0, bytes([0x83]) + JPEG2))
        self.assertEqual(out, ['NP -1 -1', 'NP -1 -1', "USE the song's first: shown", 'NP 1 -1', 'NP 1 -1',
                               "USE the song's second: kept in case the first fails", 'NP 1 1', "USE the song's third: not used",
                               'NP 1 1'])
        self.assertEqual((c1, c2), (JPEG, JPEG2))

    def test_second_id_finished_first(self):
        """the larger picture's id named before the smaller one finished: still both count (1.3.3 dropped the first)"""
        out, c1, _ = self.run_msgs((0x5001, np_msg(title='Song A', art=0x82)), (0x5001, np_msg(art=0x83)),
                                   (0xC0, bytes([0x82]) + JPEG))
        self.assertEqual(out[-2:], ["USE the song's first: shown", 'NP 1 -1'])
        self.assertEqual(c1, JPEG)

    def test_new_song_and_strangers(self):
        """a new title: the last song's pictures no longer count; a picture no id of this song named is not used"""
        out, _, _ = self.run_msgs((0x5001, np_msg(title='Song A', art=0x82)), (0xC0, bytes([0x82]) + JPEG),
                                  (0x5001, np_msg(title='Song B')), (0xC0, bytes([0x82]) + JPEG),
                                  (0x5001, np_msg(art=0x84)), (0xC0, bytes([0x84]) + b'not a picture'), (0xC0, bytes([0x84]) + JPEG))
        self.assertEqual(out, ['NP -1 -1', "USE the song's first: shown", 'NP 1 -1', 'NP -1 -1',
                               'USE not named by this song: not used', 'NP -1 -1', 'NP -1 -1', 'USE not a JPEG / PNG: not used',
                               'NP -1 -1', "USE the song's first: shown", 'NP 2 -1'])


    def ft(self, total, fid=0x82):
        """a file transfer as the iPhone sends it: setup with the size, first data (0x80), more, last (0x40)"""
        msgs = [(0xC1, bytes([fid, 0x04]) + total.to_bytes(8, 'big'))]
        data = b'\xff\xd8\xff\xe0' + b'x' * (total - 4)
        chunks = [data[i:i + 4000] for i in range(0, total, 4000)]
        for k, c in enumerate(chunks):
            ctl = (0x80 if k == 0 else 0) | (0x40 if k == len(chunks) - 1 else 0)
            msgs.append((0xC1, bytes([fid, ctl]) + c))
        return msgs

    def test_big_covers(self):
        """1.3.5_Test (the car: a 200 KB+ Melon cover cut at 204800 bytes and taken as whole): 300 KB is whole; more than 512 KB is
        cut and not used"""
        out, c1, _ = self.run_msgs((0x5001, np_msg(title='Song A', art=0x82)), *self.ft(300000))
        self.assertEqual(out[-1], 'NP 1 -1')
        self.assertEqual(len(c1), 300000)
        out, c1, _ = self.run_msgs((0x5001, np_msg(title='Song A', art=0x82)), *self.ft(600000))
        self.assertEqual(out[-1], 'NP -1 -1')
        self.assertEqual(c1, b'')


@unittest.skipUnless(CXX, 'no C++ compiler')
class LogTitle(unittest.TestCase):
    def test_utf8_whole(self):
        w = (ROOT / 'src/widget.h').read_text()
        body = w[w.index('void logTitle('):]
        body = body[:body.index('\n}\n') + 3]
        tmp = Path(tempfile.mkdtemp())
        (tmp / 't.cpp').write_text('#include <stdio.h>\ntypedef unsigned u32;\n' + body +
                                   'int main(int c, char **v) { char t[64]; logTitle(t, sizeof t, v[1]); puts(t); }\n')
        subprocess.run([CXX, '-O1', '-w', str(tmp / 't.cpp'), '-o', str(tmp / 't')], check=True)
        title = '챠우챠우-아무리 애를 쓰고 막아 보려 해도 너의 목소리가 들려'
        out = subprocess.run([str(tmp / 't'), title], capture_output=True).stdout.rstrip(b'\n')
        out.decode('utf-8')  # whole characters only
        self.assertTrue(title.encode().startswith(out))
        self.assertLessEqual(len(out), 60)
        self.assertGreater(len(out), 54)
        self.assertEqual(subprocess.run([str(tmp / 't'), 'Short'], capture_output=True).stdout, b'Short\n')


class Source(unittest.TestCase):
    def test_widget_and_kombi(self):
        w = (ROOT / 'src/widget.h').read_text()
        self.assertIn('so = base && !al;', w)  # 1.4.1_Test: the song unless the RPM screen is the everyday one
        self.assertNotIn('hud_widget_bar_off")', w)
        self.assertIn('fails < 6 && ((song && st.known && !route) || gaugeShow)', w)  # 1.4.0_Test: the song only with its switch (or the RPM screen)
        self.assertIn('now - tRoute < 2000', w)
        self.assertIn('now - tSong < 3000', w)
        self.assertIn('st.cover >= 0 && !g_coverOk && st.cover2 >= 0', w)
        self.assertNotIn('%.60s', w)
        k = (ROOT / 'src/rgkombi.cpp').read_text()
        self.assertIn('const u32 kGapMs = 5000;', k)
        self.assertIn('guidance gap longer than 5 s', k)
        self.assertIn('cover=%d\\ncover2=%d', k)

    def test_menu(self):
        out = Path(tempfile.mkdtemp()) / 'm.xml'
        subprocess.run(['python3', str(ROOT / 'tools/refine_menu.py'), str(out)], check=True)
        x = out.read_text()
        main = x.split('<hmiState id="20"')[1].split('</hmiState>')[0]
        for t in ('text="CarPlay 경로안내 설정"', 'text="HUD 위젯"', 'Update &amp; Logs', 'id="644"', 'id="643"'):
            self.assertIn(t, main)
        self.assertNotIn('checkbox', main)
        route = x.split('<hmiState id="731"')[1].split('</hmiState>')[0]
        self.assertIn('action="8" id="24" model="19" text="CarPlay 경로안내"', route)
        self.assertIn('action="242" id="245" model="243" text="도로명에 곡목 표시"', route)
        self.assertIn('<hmiAction id="730" target="731" />', x)
        self.assertIn('text="곡 정보"', x)
        self.assertEqual((ROOT / 'plugin/CarPlayMenu-hud.xml').read_text(), x, 'run build.sh')


if __name__ == '__main__':
    unittest.main()
