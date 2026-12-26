"""CPA Refine 1.4.8_Test, the car 2026-12-26 15:56: the KOMBI refused every row of 8 lanes and the output went off for the session, the
HUD widget with it. A long row is cut to 6 lanes by the owner's rule, a refused row leaves the arrow, refusals never end the worker
(the widget's state file goes on); and from the code review: a failed injection counts nothing, "back" works with two release folders of
the same name, "back" pressed while another task runs says so."""
import os
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_kombi  # noqa: E402
import test_refine_v147  # noqa: E402
import test_rgkombi  # noqa: E402
import test_usb  # noqa: E402
from test_rghook_link import HARNESS, ROOT, SESS, control, packet  # noqa: E402

S, L, R, U = '0/1000/0', '1/-90/-90', '0/1000/90', '1/-90/-90,-180'   # status / highlight / angles, as the "man" command takes them


class LaneKombi(test_kombi.FakeKombi):
    """refuses (0x81 / 0x25, as the car's) the maneuver's lane rows bad(row) is true for"""
    def __init__(self, bad):
        self.bad, self.refused = bad, 0
        super().__init__()

    def client(self, c):
        try:
            while True:
                h = self.recvn(c, 16)
                body = self.recvn(c, struct.unpack('>I', h[4:8])[0] - 8)
                svc, method, client, session = struct.unpack('>HHHH', h[:4] + h[8:12])
                with self.lock:
                    self.requests.append(dict(svc=svc, method=method, client=client, session=session, body=body))
                no = method == 0x10 and body[4:9] == b'\x1b\0\0\0\x1b' and self.bad(count(body))
                self.refused += no
                c.sendall(h[:4] + struct.pack('>I', 8) + h[8:12] + (b'\1\1\x81\x25' if no else b'\1\1\x80\0'))
        except (EOFError, OSError):
            pass
        finally:
            c.close()


def count(b):
    """the lanes in a lane model: the boundaries' count, which follows the lanes, less one"""
    n = struct.unpack('>I', b[22:26])[0]
    return struct.unpack('>I', b[26 + n:30 + n])[0] - 1


class Fit(test_kombi.Harness, unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        was = test_kombi.HARNESS
        test_kombi.HARNESS = was.replace('kombi::g_log = out;', 'kombi::g_log = out; kombi::gSeries() = true;')
        try:
            super().setUpClass()
        finally:
            test_kombi.HARNESS = was

    def lanes(self, *row):
        out = self.cmd('man 1 0 0 450 2 450 m|Main Street|' + ';'.join(row), 'MAN')[0]
        return out.split('] ')[-1].split()

    def test_the_car_s_row(self):
        got = self.lanes(S, U, L, S, S, S, S, R)
        self.assertEqual(got, ['6', '2:1', '1:6', '1:6', '2:1', '2:1', '2:7'])

    def test_six_or_fewer_unchanged(self):
        self.assertEqual(self.lanes(U, S, S, S, S, R)[0], '6')
        self.assertEqual(self.lanes(L, S, R), ['3', '1:6', '2:1', '2:7'])

    def test_a_lane_to_take_is_never_left_out(self):
        take = '1/0/0'
        got = self.lanes(L.replace('1/-90', '0/1000'), S, S, take, take, S, S, R)
        self.assertEqual(got[0], '6')
        self.assertEqual(got.count('1:1'), 2)
        self.assertEqual((got[1], got[-1]), ('2:6', '2:7'))
        self.assertEqual(self.lanes(*[take] * 7 + [R]), ['0'])       # nothing may go: the arrow alone

    def test_turns_are_never_left_out(self):
        self.assertEqual(self.lanes(L, S, L, S, R, S, R, S), ['0'])


class Worker(test_rgkombi.RgKombi):
    def lanes(self, idx, n):
        """0x5204: n straight lanes, the leftmost a left turn"""
        t = test_rgkombi.tlv
        out = t(0, b'\x0f\x0e') + t(1, struct.pack('>H', idx))
        for i in range(n):
            out += t(2, t(0, struct.pack('>H', i)) + t(1, b'\1' if not i else b'\0') + t(2, struct.pack('>h', 0 if i else -90)))
        return out

    def begin(self, bad):
        self.k.close()
        self.k = LaneKombi(bad)
        self.addCleanup(self.k.close)
        (self.cfg / 'debug_log').write_text('1')
        self.start()

    def wait_log(self, phrase, seconds=8):
        end = time.time() + seconds
        while time.time() < end:
            if phrase in self.logtext():
                return
            time.sleep(0.05)
        self.fail(phrase + ' not in ' + self.logtext()[-3000:])

    def test_a_refused_row_leaves_the_arrow(self):
        self.begin(lambda n: n == 5)               # not the template's own rows of other maneuvers
        u = test_rgkombi.update() + test_rgkombi.tlv(16, b'\0\0') + test_rgkombi.tlv(18, b'\1')
        self.msg(0x5202, test_rgkombi.maneuver(0, 1, 'Main Street'))
        self.msg(0x5204, self.lanes(0, 5))
        self.msg(0x5201, u)
        self.wait_log('refused a row of 5 lanes: the arrow without it')
        self.assertTrue(self.marker.exists())
        self.assertNotIn('of 3)', self.logtext())
        n = self.k.refused
        self.assertGreater(n, 0)
        time.sleep(6)                                               # past the 5 s between graphs: the row is not tried again
        self.assertEqual(self.k.refused, n)
        self.msg(0x5201, u.replace(b'450 m', b'400 m').replace(struct.pack('>I', 450), struct.pack('>I', 400)))
        time.sleep(0.6)
        self.assertIn('400', [self.text_at_bom(r['body'])[0] for r in self.k.take() if r['method'] == 0xA and b'\xfe\xff' in r['body'][18:]])

    def test_refused_for_good_the_widget_goes_on(self):
        self.begin(lambda n: False)
        self.k.close()
        self.k = test_kombi.FakeKombi()
        self.addCleanup(self.k.close)
        self.k.reject.add(0x3)
        self.stop()
        self.start()
        self.msg(0x5202, test_rgkombi.maneuver(0, 1, 'Main Street'))
        self.msg(0x5201, test_rgkombi.update())
        self.wait_log('(3 of 3)', 30)
        self.assertNotIn('output off', self.logtext())
        self.k.reject.clear()
        self.msg(0x5201, test_rgkombi.update(state=2))              # the route ends, a new one comes: tried at once
        time.sleep(0.6)
        self.msg(0x5202, test_rgkombi.maneuver(0, 1, 'Main Street'))
        self.msg(0x5201, test_rgkombi.update())
        self.wait_log('route start (the whole graph)', 3)


for name in [n for n in dir(test_rgkombi.RgKombi) if n.startswith('test_')]:
    setattr(Worker, name, None)                                     # its own tests run in test_rgkombi.py


class WorkerCode(unittest.TestCase):
    def test_the_worker_never_ends(self):
        s = (ROOT / 'src/rgkombi.cpp').read_text()
        loop = s.split('bool outputOff = false;')[1].split('}  // namespace')[0]
        self.assertEqual(loop.count('return 0;'), 1)                # the one after the loop
        self.assertIn('(have || within) && !outputOff && !g_out.resting(now)', loop)
        self.assertLess(loop.index('cpwWrite(now'), loop.index('if (outputOff)\n      continue;'))


class Inject(test_refine_v147.Reconnect):
    """the transport takes nothing for a while: nothing is counted, the messages go later, the link has no gap"""
    @classmethod
    def setUpClass(cls):
        was = test_refine_v147.HARNESS
        i = was.index('static long h_write(')
        j = was.index('{', i)
        cond = ' if (fail_from && getenv("INJ_FAIL")) { static int calls; if (++calls <= atoi(getenv("INJ_FAIL"))) return -1; }'
        test_refine_v147.HARNESS = was[:i] + 'extern int atoi(const char *);\nstatic int fail_from = 1;\n' + was[i:j + 1] + cond + was[j + 1:]
        try:
            super().setUpClass()
        finally:
            test_refine_v147.HARNESS = was

    def test_failed_writes(self):
        os.environ['INJ_FAIL'] = '3'
        self.addCleanup(os.environ.pop, 'INJ_FAIL', None)
        got = self.session([1.0, test_refine_v147.route(1), 0.2, test_refine_v147.route(0), 1.0])
        self.assertEqual([m for m, _ in got], [0x5200, 0x5203, 0x5200])
        self.assertEqual([q for _, q in got], [1, 2, 3])


class SameName(unittest.TestCase):
    """two versions, both in a folder named CPA: the installed one stays for keep_previous"""
    run_usb, tree = test_usb.Usb.run_usb, test_usb.Usb.tree

    def test_same_name(self):
        with tempfile.TemporaryDirectory() as d:
            r = Path(d)
            self.tree(r)
            p = r / 'var/opt/hmi/data/rw/Plugins/CarPlayMenu'
            (p / 'hud_only').write_text('1')
            (p / 'libcpprobe.so').write_text('x')
            own = r / 'fs/sda1/opt/cpa-own'
            test_usb.pkg(own / 'CPA', '1.4.7_Test')
            test_usb.pkg(r / 'mnt/umassT/CPA', '1.4.8_Test')
            s = r / 'mnt/umassT/CPA/carplay-advanced.sh'             # what the installer finds when it runs
            s.write_text(s.read_text() + '\ncat ../*/plugin/VERSION | sort | tr "\\n" " "; echo "in cpa-own"\n')
            subprocess.run('sha256sum $(find . -type f ! -name SHA256SUMS | sed "s,^./,,") > SHA256SUMS', shell=True, check=True, cwd=s.parent)
            got = self.run_usb(r, 'update', CPA_TEST_SHA256='sha256sum', USB_NO_REBOOT='1')
            self.assertEqual(got, 'ok CPA installed: restarting the head unit')
            self.assertIn('1.4.7_Test 1.4.8_Test in cpa-own', (r / 'dev/shmem/carplaymenu-update.log').read_text())
            self.assertEqual([f.name for f in own.iterdir()], ['CPA'])


class Busy(unittest.TestCase):
    def test_said_on_the_page(self):
        fn = (ROOT / 'src/cpm.cpp').read_text().split('bool start(int kind) {')[1].split('go:')[0]
        self.assertIn('backStatus("Busy: another task is running"', fn)
        self.assertLess(fn.index('if (kind == 3)'), fn.index('busy with the last one'))


for name in [n for n in dir(test_refine_v147.Reconnect) if n.startswith('test_')]:
    if name != 'test_dropped_route_is_asked_for_again':
        setattr(Inject, name, None)

if __name__ == '__main__':
    unittest.main()
