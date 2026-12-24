"""rghook.c tests kept from the MOST HUD test files that CPA Refine 1.1.4 took out (G series only): the next maneuver in the route file
(from test_hud_issue44.py), the iAP2 message lines (test_hud_v1801.py), the arrival time and NowPlaying lines (test_hud_v1802.py),
the song (rg_song) and the route load mark (test_hud_v1803.py)."""
import os
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

try:
    from test_rghook_lanes import HARNESS as RG_HARNESS, ROOT, tlv
    from test_rghook_reroute import maneuver, update
    import test_rghook_lanes as lanes
except ImportError:
    from tests.test_rghook_lanes import HARNESS as RG_HARNESS, ROOT, tlv
    from tests.test_rghook_reroute import maneuver, update
    import tests.test_rghook_lanes as lanes


class RgHookNext(unittest.TestCase):
    """librghook publishes the maneuver after the one shown"""
    @classmethod
    def setUpClass(cls):
        if not shutil.which('clang'):
            raise unittest.SkipTest('clang not found')
        cls.tmp = tempfile.TemporaryDirectory(prefix='rghook-44-')
        d = Path(cls.tmp.name)
        (d / 'h.c').write_text(RG_HARNESS)
        cls.exe = d / 'h'
        subprocess.run(['clang', '-w', '-I', str(ROOT / 'src'), '-o', str(cls.exe), str(d / 'h.c')], check=True)
        cls.cfg = d / 'cfg'
        cls.cfg.mkdir()

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_msgs(self, *msgs):
        pps = Path(self.tmp.name) / 'routeguidance'
        if pps.exists():
            pps.unlink()
        args = [str(self.exe)]
        for mid, payload in msgs:
            args += ['%x' % mid, payload.hex()]
        subprocess.run(args, check=True, env=dict(os.environ, RGHOOK_PPS=str(pps), RGHOOK_CFG=str(self.cfg)))
        text = pps.read_text(errors='replace').split('\0')[0]
        return text, dict(l.split(':', 2)[0::2] for l in text.splitlines() if l.count(':') >= 2)

    def test_next_maneuver_published(self):
        text, out = self.run_msgs((0x5202, maneuver(1, 1, 300)), (0x5202, maneuver(2, 2, 2000, b'Byeollae')),
                                  (0x5201, update([1, 2], 120, b'120 m')))
        self.assertEqual(out['maneuver_index'], '1')
        self.assertEqual((out['next_maneuver_index'], out['next_maneuver_type'], out['next_maneuver_step_length']), ('2', '2', '2000'))
        self.assertEqual(out['next_maneuver_step_string'], '2.0 km')
        self.assertEqual(out['next_maneuver_driving_side'], '0')
        self.assertEqual(text.splitlines()[-1], 'next_maneuver_step_string::2.0 km')  # last in the record
        _, out = self.run_msgs((0x5202, maneuver(1, 1, 300)), (0x5202, maneuver(2, 2, 450)), (0x5201, update([1, 2], 120, b'120 m')))
        self.assertEqual(out['next_maneuver_step_string'], '450 m')

    def test_after_the_start_marker_skip(self):
        _, out = self.run_msgs((0x5202, maneuver(0, 11, 0)), (0x5202, maneuver(1, 1, 160)), (0x5202, maneuver(2, 2, 900)),
                               (0x5201, update([0, 1], 0, b'0 m')))
        self.assertEqual(out['maneuver_index'], '1')       # the start marker skipped (cur_view)
        self.assertEqual(out['next_maneuver_index'], '2')  # the one after the shown one
        self.assertEqual(out['next_maneuver_step_string'], '900 m')

    def test_not_sent_or_a_start_marker(self):
        _, out = self.run_msgs((0x5202, maneuver(1, 1, 300)), (0x5201, update([1, 2], 120, b'120 m')))
        self.assertNotIn('next_maneuver_index', out)
        _, out = self.run_msgs((0x5202, maneuver(1, 1, 300)), (0x5202, maneuver(2, 11, 0)), (0x5201, update([1, 2], 120, b'120 m')))
        self.assertNotIn('next_maneuver_index', out)
        _, out = self.run_msgs((0x5202, maneuver(1, 1, 300)), (0x5202, maneuver(2, 2, 0)), (0x5201, update([1, 2], 120, b'120 m')))
        self.assertEqual((out['next_maneuver_type'], out['next_maneuver_step_string']), ('2', ''))  # no step length: no distance


class RghookIap2Lines(unittest.TestCase):
    def test_source(self):
        """every control message with debug_log, its time, 10 MB cap; the first 3 of each id with 64 bytes"""
        src = (ROOT / 'src' / 'rghook.c').read_text()
        self.assertIn('#define kMidMax (10ul << 20)', src)
        self.assertNotIn('nlogged >= 400', src)
        self.assertIn('"%u.%03u iap2 %s %04x len %u"', src)
        self.assertIn('u32 m = ml < 64 ? ml : 64;', src)
        self.assertIn('shown < 3', src)


class RghookV1802(unittest.TestCase):
    def test_source(self):
        """the arrival time and the remaining distance's units in the route file; NowPlaying (5001) whole, 18-byte ones not"""
        src = (ROOT / 'src' / 'rghook.c').read_text()
        self.assertIn('"eta:n:%u\\ndistance_remaining_units:n:%u\\n", st.eta, st.rem_units', src)
        self.assertIn("mid == 0x5001 && dir[0] == 'i' && ml != 18", src)
        self.assertIn('np_lines < 2000', src)


NP_HARNESS = lanes.HARNESS.replace('    on_rg((u32)strtol(argv[i], 0, 16), b, n);', '''    u32 mid = (u32)strtol(argv[i], 0, 16);
    if (mid == 0x5001) on_np(b, n); else on_rg(mid, b, n);
    char t[128], a[128]; unsigned seq; int k = rg_song(t, a, sizeof t, &seq);
    printf("SONG %d %u [%s] [%s]\\n", k, seq, t, a);''')


def np_msg(**f):
    ids = {'title': 1, 'album': 6, 'artist': 12}
    inner = b''.join(lanes.tlv(ids[k], v.encode() + b'\0') for k, v in f.items())
    return lanes.tlv(0, lanes.tlv(0, b'\0' * 8) + inner) + lanes.tlv(1, lanes.tlv(0, b'\x01'))


class RghookV1803(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not shutil.which('clang'):
            raise unittest.SkipTest('clang not found')
        cls.tmp = tempfile.TemporaryDirectory(prefix='rghook-v1803-')
        d = Path(cls.tmp.name)
        (d / 'h.c').write_text(NP_HARNESS)
        cls.exe = d / 'h'
        subprocess.run(['clang', '-w', '-I', str(ROOT / 'src'), '-o', str(cls.exe), str(d / 'h.c')], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_msgs(self, *msgs):
        pps = Path(self.tmp.name) / 'routeguidance'
        if pps.exists():
            pps.unlink()
        args = [str(self.exe)]
        for mid, payload in msgs:
            args += ['%x' % mid, payload.hex()]
        r = subprocess.run(args, check=True, capture_output=True, text=True,
                           env=dict(os.environ, RGHOOK_PPS=str(pps), RGHOOK_CFG=str(Path(self.tmp.name))))
        return [l for l in r.stdout.splitlines() if l.startswith('SONG')], pps.read_text() if pps.exists() else ''

    def test_songs(self):
        s, _ = self.run_msgs((0x5001, np_msg(title='Song One', artist='Artist A', album='X')),
                             (0x5001, np_msg(title='Song Two', album='Her')),   # the artist left out: the same
                             (0x5001, np_msg(title='Song Two')),                # the same song again
                             (0x5001, np_msg(title='')),                       # stopped
                             (0x5001, np_msg(title='Song Two')),                # played again
                             (0x5001, np_msg(album='Y')),                      # no title or artist
                             (0x5001, np_msg(title='노래셋', artist='가수나')))
        self.assertEqual(s, ['SONG 1 0 [Song One] [Artist A]', 'SONG 1 1 [Song Two] [Artist A]', 'SONG 1 1 [Song Two] [Artist A]',
                             'SONG 1 1 [Song Two] [Artist A]', 'SONG 1 1 [Song Two] [Artist A]', 'SONG 1 1 [Song Two] [Artist A]',
                             'SONG 1 2 [노래셋] [가수나]'])
        s, _ = self.run_msgs((0x5001, np_msg(title='')), (0x5001, np_msg(album='Y')))
        self.assertEqual(s, ['SONG 0 0 [] []', 'SONG 0 0 [] []'])

    def test_route_load_mark(self):
        st = lambda v: lanes.tlv(0, struct.pack('>H', 0x0F0E)) + lanes.tlv(1, bytes([v]))
        _, f = self.run_msgs((0x5201, st(1)))
        self.assertIn('route_load_ms:n:0\n', f)
        _, f = self.run_msgs((0x5201, st(3)), (0x5201, st(0)), (0x5201, st(3)), (0x5201, st(1)))
        m = re.search(r'route_load_ms:n:(\d+)', f)
        self.assertTrue(m and int(m.group(1)) % 2 == 1 and int(m.group(1)) > 1, f)  # two loads: another mark each, never 0


if __name__ == '__main__':
    unittest.main()
