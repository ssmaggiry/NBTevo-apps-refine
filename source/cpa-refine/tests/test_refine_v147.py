"""CPA Refine 1.4.7_Test (src/rghook.c), the car 2026-12-25: connected again within a route, the iPhone names the route for about 4 s
and then drops it (state 0): guidance is asked for again (Stop 0x5203, Start 0x5200), the link numbering stays gap-free, and nothing is
asked for at an arrival, at a later end of a route, or once a route is back. And a CarPlay session's log under 4 KB is not kept."""
import os
import re
import shutil
import socket
import struct
import subprocess
import tempfile
import time
import unittest
from pathlib import Path

import sys
sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'tools'))
import test_installer  # noqa: E402
import test_usb  # noqa: E402
from test_rghook_link import HARNESS, ROOT, SESS, control, packet, tlv  # noqa: E402


def route(state, extra=b''):
    return control(0x5201, tlv(0, b'\x0f\x0e') + tlv(1, bytes([state])) + extra)


class Reconnect(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not shutil.which('clang'):
            raise unittest.SkipTest('clang not found')
        cls.tmp = tempfile.TemporaryDirectory(prefix='rghook-147-')
        d = Path(cls.tmp.name)
        # the harness has no clock (init() is skipped): the computer's own (2 is QNX's CLOCK_MONOTONIC, 1 is Linux's)
        (d / 'h.c').write_text(HARNESS.replace('int main(', 'extern int clock_gettime(int, struct rg_ts *);\n'
                                                'static int h_clock(int c, struct rg_ts *t) { return clock_gettime(1, t); }\nint main(', 1)
                               .replace('inited = 1;', 'inited = 1; r_clock = h_clock;', 1))
        cls.exe = d / 'h'
        subprocess.run(['clang', '-w', '-I', str(ROOT / 'src'), '-o', str(cls.exe), str(d / 'h.c')], check=True)
        log = HARNESS[:HARNESS.index('int main')] + r'''
int main(int argc, char **argv) {
  r_open = h_open; r_write = (long (*)(int, const void *, size_t))h_write; r_read = (long (*)(int, void *, size_t))h_read;
  r_close = close; r_unlink = unlink; inited = 1; logfd = -2;
  log_text("new session\n");
  return 0;
}
'''
        (d / 'l.c').write_text(log)
        cls.logexe = d / 'l'
        subprocess.run(['clang', '-w', '-I', str(ROOT / 'src'), '-o', str(cls.logexe), str(d / 'l.c'), '-ldl'], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def session(self, steps):
        """steps: seconds to wait, or a control message from the iPhone; [(message id, link sequence number)] the iPhone got"""
        a, b = socket.socketpair()
        env = dict(os.environ, RGHOOK_CFG=self.tmp.name)
        p = subprocess.Popen([str(self.exe), str(a.fileno()), '4096', str(SESS)], pass_fds=[a.fileno()],
                             stdout=subprocess.DEVNULL, env=env)
        a.close()
        seq = 10
        for s in [control(0x1D02), control(0xAA05)] + steps:
            if isinstance(s, bytes):
                b.sendall(packet(seq, 0, SESS, s))
                seq += 1
            else:   # the song's position keeps coming, about as in the car
                end = time.time() + s
                while time.time() < end:
                    b.sendall(packet(seq, 0, SESS, control(0x4E0D)))
                    seq += 1
                    time.sleep(0.1)
        time.sleep(0.2)
        b.shutdown(socket.SHUT_WR)
        data = b''
        while True:
            c = b.recv(65536)
            if not c:
                break
            data += c
        p.wait(10)
        b.close()
        out, i = [], 0
        while i < len(data):
            ln = struct.unpack('>H', data[i + 2:i + 4])[0]
            self.assertEqual(sum(data[i:i + 9]) & 0xff, 0)
            self.assertEqual(sum(data[i + 9:i + ln]) & 0xff, 0)
            out.append((struct.unpack('>H', data[i + 13:i + 15])[0], data[i + 5]))
            i += ln
        return out

    def test_dropped_route_is_asked_for_again(self):
        got = self.session([route(0), route(1), 0.3, route(0), 1.0])
        self.assertEqual([m for m, _ in got], [0x5200, 0x5203, 0x5200])
        self.assertEqual([q for _, q in got], [1, 2, 3])

    def test_second_time_while_still_dropped(self):
        got = self.session([route(1), route(0), 3.6])
        self.assertEqual([m for m, _ in got], [0x5200] + [0x5203, 0x5200] * 2)

    def test_not_again_once_the_route_is_back(self):
        got = self.session([route(1), route(0), 0.8, route(1), 3.0])
        self.assertEqual([m for m, _ in got], [0x5200, 0x5203, 0x5200])

    def test_nothing_without_a_route_or_at_an_arrival(self):
        near = tlv(10, struct.pack('>I', 40)) + tlv(11, b'40\0')
        for steps in ([route(0), 1.0], [route(1), 1.0], [route(1), route(2), 1.0], [route(1, near), route(0), 1.0]):
            self.assertEqual([m for m, _ in self.session(steps)], [0x5200])

    def test_short_log_not_kept(self):
        d = Path(self.tmp.name)
        lp = d / 'rghook.log'
        env = dict(os.environ, RGHOOK_LOG=str(lp), RGHOOK_CFG=str(d))
        (d / 'rghook.log.1').write_text('the drive')
        lp.write_text('x' * 2500)
        subprocess.run([str(self.logexe)], env=env, check=True)
        self.assertEqual((d / 'rghook.log.1').read_text(), 'the drive')
        self.assertEqual(lp.read_text(), 'new session\n')
        lp.write_text('y' * 5000)
        subprocess.run([str(self.logexe)], env=env, check=True)
        self.assertEqual((d / 'rghook.log.1').read_text(), 'y' * 5000)
        self.assertEqual((d / 'rghook.log.2').read_text(), 'the drive')


class SafeModePage(unittest.TestCase):
    """1.4.7_Test (the owner, 2026-12-26): leaving boot.sh's safe mode from the menu, with a warning page before it"""
    def setUp(self):
        self.cpm = (ROOT / 'src/cpm.cpp').read_text()

    def test_pages(self):
        import refine_menu
        for version, row in (('1.4.7_Test', 'CPA Refine v1.4.7_Test'), ('1.4.7', 'CPA Refine v1.4.7_build by burrow')):
            x = refine_menu.build(version)
            state = {m[0]: m[1] for m in re.findall(r'<hmiState id="(\d+)"(.*?)</hmiState>', x, re.S)}
            self.assertNotIn('action="790"', state['20'])  # 1.4.8_Test: on the Update & Logs page, its sixth and last line
            self.assertIn('<label id="643" model="632" />', state['20'])
            self.assertEqual(re.findall('<(?:button|checkbox|label) .*', state['621'])[-1], '<button action="790" id="672" text="%s" />' % row)
            self.assertEqual(len(re.findall('<(?:button|checkbox|label) ', state['621'])), 6)
            for target in (791, 801, 811):  # hidden behind the version row, each behind its own page
                self.assertIn('<hmiAction id="%d" target="%d" />' % (target - 1, target), x)
            for a in ('action="196"', 'action="814"', '안전 모드', '되돌리기'):
                self.assertNotIn(a, state['20'])
            self.assertIn('action="800"', state['791'])
            self.assertNotIn('checkbox', state['791'])
            self.assertEqual('action="810"' in state['791'], version.endswith('_Test'))  # a release has no way back row
            self.assertLess(state['801'].index('먼저 로그를 USB에 복사하세요'), state['801'].index('action="196"'))
            self.assertIn('action="814" id="816" model="815"', state['811'])
            self.assertEqual(re.findall('<(?:button|checkbox|label) .*', state['801'])[-1], '<label id="798" model="640" />')
            self.assertEqual(len(re.findall('<(?:button|checkbox|label) ', state['801'])), 6)  # 1.4.7_Test: the count, last
            for i in (635, 636, 637, 638, 639, 640):
                self.assertIn('raDataModel id="%d"' % i, x)
            for s in state.values():
                self.assertLessEqual(len(re.findall('<(?:button|checkbox|label) ', s)), 7)
            ids = re.findall(r' id="(\d+)"', x)
            self.assertEqual(len(ids), len(set(ids)))
        for t in ('kActReboot = 196, kModelReboot = 197', 'kTextSafe = 635, kTextSafeHint = 636',
                  'kActBack = 814, kModelBack = 815, kTextBack = 637, kTextBackStatus = 638, kTextBackHint = 639'):
            self.assertIn(t, self.cpm)

    def test_only_in_safe_mode(self):
        fn = self.cpm.split('bool onReboot(void *, const bmw::Parcel &) {')[1].split('\n}\n')[0]
        self.assertLess(fn.index('if (kHudOnly && !g_safe)'), fn.index('return start(2);'))
        self.assertIn('return true;', fn[:fn.index('return start(2);')])
        run = self.cpm.split('void *thread(void *a) {')[1]
        self.assertLess(run.index('unlink(kSafeMode);'), run.index('act);'))  # gone before the restart is asked for

    def test_count(self):
        """1.4.7_Test: the count shown is the one boot.sh uses at the next boot; the way out clears it at once"""
        fn = self.cpm.split('void countText() {')[1].split('\n}\n')[0]
        src = '''#include <stdio.h>
#include <fcntl.h>
#include <unistd.h>
static const char *kBootPending = "boot_pending", *kSafeMode = "safe_mode";
static const unsigned kTextCount = 640;
static bool flagGet(const char *p) { return access(p, 0) == 0; }
static void setText(unsigned, const char *t) { puts(t); }
int main() {''' + fn.replace('/var/opt/hmi/data/rw/carplaymenu/', '') + '\n}\n'
        with tempfile.TemporaryDirectory() as d:
            d = Path(d)
            (d / 'c.cpp').write_text(src)
            subprocess.run(['clang++', '-w', '-o', str(d / 'c'), str(d / 'c.cpp')], check=True)

            def shown(**files):
                for f in ('boot_pending', 'safe_mode', 'boot_strikes'):
                    (d / f).unlink(missing_ok=True)
                    if f in files:
                        (d / f).write_text(files[f] + '\n')
                t = subprocess.run([str(d / 'c')], cwd=d, capture_output=True, text=True, check=True).stdout.strip()
                self.assertLessEqual(len(t), 36)
                return t
            self.assertEqual(shown(boot_strikes='1', boot_pending='1'), 'Short boots in a row: 1 / 2')
            self.assertEqual(shown(boot_strikes='1'), 'Short boots in a row: 0 / 2')  # this boot has run its minute
            self.assertEqual(shown(boot_strikes='1', boot_pending='1', safe_mode='1'), 'Short boots in safe mode: 1 / 2')
            self.assertEqual(shown(), 'Short boots in a row: 0 / 2')
        run = self.cpm.split('void *thread(void *a) {')[1]
        self.assertLess(run.index('unlink(kBootPending);'), run.index('countText();'))
        stable = self.cpm.split('void *stableThread(void *) {')[1].split('\n}\n')[0]
        self.assertLess(stable.index('unlink(kBootPending);'), stable.index('usb::countText();'))

    def test_lines_fit(self):
        for a, b in re.findall(r'(?:safe|back)Status\("([^"]*)", "([^"]*)"\)', self.cpm):
            self.assertLessEqual(max(len(a), len(b)), 36)


class Back(unittest.TestCase):
    """usb.sh back: the kept release folder checked and installed, no stick needed"""
    run_usb, tree = test_usb.Usb.run_usb, test_usb.Usb.tree

    def test_back(self):
        with tempfile.TemporaryDirectory() as d:
            r = Path(d)
            self.tree(r)
            shutil.rmtree(r / 'mnt/umassT')
            p = r / 'var/opt/hmi/data/rw/Plugins/CarPlayMenu'
            (p / 'hud_only').write_text('1')
            (p / 'libcpprobe.so').write_text('x')
            env = dict(CPA_TEST_SHA256='sha256sum', USB_NO_REBOOT='1')
            self.assertTrue(self.run_usb(r, 'back', **env).startswith('fail no previous version kept'))
            kept = r / 'fs/sda1/opt/cpa-prev/CPA_Refine_v1.4.6_Test'
            now = r / 'fs/sda1/opt/cpa-own/CPA_Refine_v1.4.7_Test'
            test_usb.pkg(kept, '1.4.6_Test')
            test_usb.pkg(now, '1.4.7_Test')
            cfg = r / 'fs/sda1/opt/hmi/data/ID5/carplaymenu'
            for f in ('safe_mode', 'boot_strikes', 'boot_pending'):
                (cfg / f).write_text('1')
            (kept / 'VERSION.txt').write_text('not in SHA256SUMS')
            (kept / 'carplay-advanced.sh').write_text('echo changed')
            self.assertEqual(self.run_usb(r, 'back', **env), 'fail update: carplay-advanced.sh differs from SHA256SUMS')
            self.assertTrue(now.is_dir() and (cfg / 'safe_mode').exists())
            test_usb.pkg(kept, '1.4.6_Test')
            self.assertEqual(self.run_usb(r, 'back', **env), 'ok CPA_Refine_v1.4.6_Test installed: restarting the head unit')
            self.assertIn('--payload %s/fs/sda1/opt/cpa-own/CPA_Refine_v1.4.6_Test/plugin' % r,
                          (r / 'dev/shmem/carplaymenu-update.log').read_text())
            self.assertTrue(kept.is_dir())
            self.assertFalse(now.exists())
            self.assertFalse([f for f in ('safe_mode', 'boot_strikes', 'boot_pending') if (cfg / f).exists()])


class KeepPrevious(test_installer.Base, unittest.TestCase):
    """carplay-advanced.sh keep_previous, the real installer in a fake tree"""
    SHELL = shutil.which('ksh') or '/bin/sh'

    def setUp(self):
        super().setUp()
        self.own, self.prev = self.root / 'fs/sda1/opt/cpa-own', self.root / 'fs/sda1/opt/cpa-prev'
        s = self.script.read_text()
        for k, v in (('CPA_OWN', self.own), ('CPA_PREV', self.prev)):
            s, n = re.subn(r'(?m)^%s=\S+' % k, '%s=%s' % (k, v), s)
            self.assertEqual(n, 1)
        self.script.write_text(s)

    def put(self, version):
        """what usb.sh does: the release folder copied to cpa-own, the installer run from it, the other copies removed"""
        f = self.own / ('CPA_Refine_v' + version)
        shutil.rmtree(f, ignore_errors=True)
        f.mkdir(parents=True)
        shutil.copytree(self.payload(version.encode()), f / 'plugin')
        (f / 'plugin/gauge_bar.png').write_bytes(b'png')
        (f / 'plugin/VERSION').write_text(version + '\n')
        (f / 'SHA256SUMS').write_text('x')
        (f / 'carplay-advanced.sh').write_text('x')
        out = self.run_script('install', '--payload', str(f / 'plugin'), '--kind', 'id6', '--mode', 'hud', '--yes')
        self.assertIn('SUCCESS: install completed', out)
        for o in self.own.iterdir():
            if o != f:
                shutil.rmtree(o)

    def kept(self):
        f = self.p['SETTINGS'] / 'prev_version'
        names = sorted(d.name for d in self.prev.iterdir()) if self.prev.is_dir() else []
        return names, f.read_text().strip() if f.exists() else None

    def test_kept(self):
        self.put('1.4.6_Test')
        self.assertEqual(self.kept(), ([], None))
        self.put('1.4.7_Test')
        self.assertEqual(self.kept(), (['CPA_Refine_v1.4.6_Test'], '1.4.6_Test'))
        self.put('1.4.7_Test')  # the same version again: the kept one stays
        self.assertEqual(self.kept(), (['CPA_Refine_v1.4.6_Test'], '1.4.6_Test'))
        bad = self.own / 'CPA_Refine_v9'  # a failed update's leftover is not the installed version
        shutil.copytree(self.own / 'CPA_Refine_v1.4.7_Test', bad)
        (bad / 'plugin/VERSION').write_text('9\n')
        (bad / 'plugin/libCarPlayMenu-hud.so').write_bytes(b'other')
        self.put('1.4.8_Test')
        self.assertEqual(self.kept(), (['CPA_Refine_v1.4.7_Test'], '1.4.7_Test'))
        self.put('1.4.7_Test')  # gone back: the way forward is kept
        self.assertEqual(self.kept(), (['CPA_Refine_v1.4.8_Test'], '1.4.8_Test'))


if __name__ == '__main__':
    unittest.main()
