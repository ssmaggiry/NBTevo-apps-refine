"""CPA Refine 1.3.6_Test: src/widget.h's loop against a fake cluster (DisplaySink 30503, Guidance 30502 on 127.0.0.1) and a fake
Screen (widget_loop_host.cpp). The car, 2026-12-22: with the HUD off the last HUD picture stood tiny over the rev counter. Moved to
the instrument display, the widget must take its guidance and window off and come back once the HUD is back."""
import os
import shutil
import socket
import struct
import subprocess
import tempfile
import threading
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CXX = shutil.which('g++')
HUD, DIALS = (277, 160, 0), (620, 313, 1)


class Cluster:
    def __init__(self, sink):
        self.sink, self.calls, self.sinks, self.stop = sink, [], [], False
        self.ls = [self.serve(30503, self.on_sink), self.serve(30502, self.on_guidance)]

    def serve(self, port, fn):
        s = socket.socket()
        s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        s.bind(('127.0.0.1', port))
        s.listen(8)

        def run():
            while True:
                try:
                    c, _ = s.accept()
                except OSError:
                    return
                threading.Thread(target=fn, args=(c,), daemon=True).start()
        threading.Thread(target=run, daemon=True).start()
        return s

    def name(self, c):
        w, h, sel = self.sink
        c.sendall(struct.pack('>IIIBBBB', 0xb0098001, 21, 0, 1, 1, 2, 0) + struct.pack('>dHHB', 1.0, w, h, sel))

    def on_sink(self, c):
        self.sinks.append(c)
        self.name(c)
        try:
            while c.recv(4096):
                pass
        except OSError:
            pass
        self.sinks.remove(c)

    def on_guidance(self, c):
        self.calls.append((time.monotonic(), 'open'))
        f = c.makefile('rb')
        while True:
            h = f.read(16)
            if len(h) < 16:
                break
            f.read(struct.unpack('>I', h[4:8])[0] - 8)
            self.calls.append((time.monotonic(), struct.unpack('>H', h[2:4])[0]))
            c.sendall(h[:4] + struct.pack('>I', 8) + h[8:14] + b'\x80\0')
        self.calls.append((time.monotonic(), 'closed'))

    def move(self, sink, tell=True):
        self.sink = sink
        for c in list(self.sinks) if tell else []:
            self.name(c)

    def close(self):
        for s in self.ls:
            s.shutdown(socket.SHUT_RDWR)  # wakes accept(), which else keeps the port
            s.close()


@unittest.skipUnless(CXX, 'g++ not found')
class Loop(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(prefix='widget-loop-')
        cls.exe = Path(cls.tmp.name) / 'w'
        wrap = ','.join('--wrap=' + n for n in ('open', 'unlink', 'rename', 'connect', 'sendto'))
        subprocess.run([CXX, '-std=gnu++17', '-O1', '-w', '-I', str(ROOT / 'src'), '-o', str(cls.exe),
                        str(ROOT / 'tests/widget_loop_host.cpp'), '-Wl,' + wrap], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def start(self, sink, carplay=True, args=(), widget=True, live=False):
        self.d = Path(tempfile.mkdtemp(dir=self.tmp.name))
        (self.d / 'logs').mkdir()
        if widget:
            (self.d / 'hud_widget').write_text('1')
        if live:
            (self.d / 'widget_live').write_text('1')
        self.k = Cluster(sink)
        self.addCleanup(self.k.close)
        self.have, self.on, self.mode, self.known, self.gen = 0, True, None, 1, 0

        def feed():
            while self.on and carplay:
                t = int(time.monotonic() * 1000) & 0x7fffffff
                p = self.d / 'state.new'
                p.write_text(f't={t}\nhave={self.have}\nbmw=0\nknown={self.known}\nstatus=1\ndur=200000\npos=1000\npos_known=1\ncover=-1\ncover2=-1\n'
                             f'gen={self.gen}\ntitle=Song\nartist=Artist\nend\n')
                p.rename(self.d / 'carplaymenu-widget.state')
                time.sleep(0.2)
        threading.Thread(target=feed, daemon=True).start()
        self.p = subprocess.Popen([str(self.exe), *args], env=dict(os.environ, WL_DIR=str(self.d), CPM_WIDGET='1'))

        def end():
            self.on = False
            self.p.kill()
            self.p.wait()
        self.addCleanup(end)

    def events(self):
        f = self.d / 'events'
        return [l.split(' ', 1) for l in f.read_text().splitlines()] if f.exists() else []

    def names(self):
        return [e[1] for e in self.events()]

    def log(self):
        f = self.d / 'carplaymenu-widget.log'
        return f.read_text() if f.exists() else ''

    def until(self, what, seconds):
        end = time.monotonic() + seconds
        while time.monotonic() < end:
            if what():
                return
            time.sleep(0.05)
        self.fail('not within %s s\n%s\n%s' % (seconds, self.log(), self.names()))

    def test_off_the_dials_and_back(self):
        self.start(HUD)
        self.until(lambda: 'post' in self.names(), 5)
        self.assertTrue((self.d / 'widget_live').exists())
        before = len(self.k.calls)
        self.k.move(DIALS)
        self.until(lambda: self.names()[-1] == 'window gone', 2)
        self.assertEqual(self.k.calls[-1][1], 'closed')
        self.assertGreater(len(self.k.calls), before + 1)        # the factory cancel went before
        self.assertFalse((self.d / 'widget_live').exists())
        n = len(self.names())
        time.sleep(6)                                            # past the 5 s repost: nothing of ours
        self.assertEqual(len(self.names()), n)
        self.k.move(HUD)
        self.until(lambda: self.names()[n:n + 2] == ['window', 'post'], 3)
        self.assertIn('the HUD is back: the song again', self.log())
        self.assertTrue((self.d / 'widget_live').exists())
        self.assertIsNone(self.p.poll())

    def test_back_without_being_told(self):
        """the cluster says nothing when the HUD is back: asked anew after 10 s"""
        self.start(HUD)
        self.until(lambda: 'post' in self.names(), 5)
        self.k.move(DIALS)
        self.until(lambda: self.names()[-1] == 'window gone', 2)
        self.k.move(HUD, tell=False)
        self.until(lambda: self.names()[-1] == 'post', 13)

    def test_hud_off_from_the_start(self):
        """until 1.3.5 six refused opens and the widget was off for the boot"""
        self.start(DIALS)
        self.until(lambda: 'waiting, nothing shown' in self.log(), 5)
        time.sleep(1)
        self.assertEqual((self.names(), self.k.calls), ([], []))
        self.k.move(HUD)
        self.until(lambda: 'post' in self.names(), 3)

    def rpm(self, known=1):
        """the RPM screen (Sport) up"""
        self.start(HUD)
        self.known = known
        self.cds(3000, 7, mode=3)
        self.until(lambda: 'Sport: the RPM screen' in self.log() and self.names()[-5:] == ['post'] * 5, 8)

    def cds(self, rpm, gear, mode=4):
        """1.4.1_Test: the plugin's CDS record, as cpm.cpp cdsWrite, every 0.1 s; the RPM moves a little, as an engine's"""
        self.mode = mode

        def feed():
            k = 0
            while self.on:
                k += 1
                t = int(time.monotonic() * 1000) & 0x7fffffff
                p = self.d / 'cds.new'
                p.write_text(f't={t}\nrpm={rpm + k % 2 * 200}\ngear={gear}\nmode={self.mode}\nend\n')
                p.rename(self.d / 'carplaymenu-cds.state')
                time.sleep(0.1)
        threading.Thread(target=feed, daemon=True).start()

    def test_rpm_always(self):
        """the menu's "시프트 인디케이터": in Comfort too, song or not; back to the song when chosen"""
        self.start(HUD)
        self.cds(2500, 7)
        self.until(lambda: 'post' in self.names(), 5)
        (self.d / 'hud_widget_rpm').write_text('1')
        self.until(lambda: 'widget: the RPM screen\n' in self.log() and self.names()[-5:] == ['post'] * 5, 5)
        self.known = 0
        n = len(self.names())
        time.sleep(1.5)
        self.assertGreater(len(self.names()), n + 20)  # up to 25 a second while the bar moves
        self.assertRegex((self.d / 'carplaymenu-gauge.want').read_text(), r'^\d+ 1\n')
        self.assertNotIn('window gone', self.names())
        self.known = 1
        time.sleep(0.5)
        (self.d / 'hud_widget_rpm').unlink()
        self.until(lambda: 'the song again' in self.log(), 4)
        self.assertRegex(self.log(), r'widget: RPM screen: \d+ pictures in \d+\.\d s \(a post')
        self.assertNotIn('window gone', self.names())

    def test_sport(self):
        """1.4.1_Test (the owner): the three Sport modes show the RPM screen, Comfort and Eco Pro the song; the gear says nothing"""
        self.start(HUD)
        self.cds(2500, 7, mode=4)
        self.until(lambda: 'post' in self.names(), 5)
        time.sleep(1.5)
        self.assertNotIn('the RPM screen\n', self.log())
        self.assertRegex((self.d / 'carplaymenu-gauge.want').read_text(), r'^\d+ 0\n')
        for m, up in ((1, 1), (9, 1), (2, 2), (4, 2), (3, 3), (10, 3)):
            self.mode = m
            if m in (1, 2, 3):
                self.until(lambda: self.log().count('Sport: the RPM screen') == up, 2)
            else:
                self.until(lambda: self.log().count('widget: the song again') == up, 3)
        self.assertNotIn('window gone', self.names())
        self.assertIn('drive mode 9', self.log())

    def test_still_bar_posts_once_a_second(self):
        self.start(HUD)
        (self.d / 'hud_widget_rpm').write_text('1')
        self.on_rpm = int(time.monotonic() * 1000) & 0x7fffffff
        (self.d / 'carplaymenu-cds.state').write_text(f't={self.on_rpm}\nrpm=0\ngear=4\nmode=4\nend\n')  # the engine stopped
        self.until(lambda: 'widget: the RPM screen\n' in self.log(), 5)
        time.sleep(1)
        n = len(self.names())
        time.sleep(3)
        self.assertIn(len(self.names()) - n, (2, 3, 4))

    def test_sport_off_in_the_menu(self):
        self.start(HUD)
        (self.d / 'hud_sport_rpm_off').write_text('1')
        self.until(lambda: 'in Sport: no, over a route: yes' in self.log(), 4)
        self.cds(2500, 7, mode=3)
        time.sleep(1.5)
        self.assertNotIn('Sport: the RPM screen', self.log())

    def test_rpm_off_the_dials_and_back(self):
        self.rpm()
        self.k.move(DIALS)
        self.until(lambda: self.names()[-1] == 'window gone', 2)
        self.assertEqual(self.k.calls[-1][1], 'closed')
        time.sleep(1)
        n, want = len(self.names()), (self.d / 'carplaymenu-gauge.want').read_text()
        time.sleep(5)
        self.assertEqual(len(self.names()), n)                   # still Sport: nothing over the rev counter
        self.assertEqual((self.d / 'carplaymenu-gauge.want').read_text(), want)  # and no RPM is asked for
        self.k.move(HUD)
        self.until(lambda: self.names()[n:n + 1] == ['window'] and self.names()[n:].count('post') > 10, 4)
        self.assertEqual(self.log().count('Sport: the RPM screen'), 2)

    def test_rpm_without_a_song_waits_open(self):
        self.rpm(known=0)
        self.k.move(DIALS)
        self.until(lambda: self.names()[-1] == 'window gone', 2)
        n = len(self.names())
        time.sleep(4)
        self.assertEqual(len(self.names()), n)
        self.assertEqual(self.log().count('widget: opening'), 1)  # not closed and opened over and over
        self.k.move(HUD)
        self.until(lambda: self.names()[-1] == 'post' and len(self.names()) > n + 5, 4)

    def test_flicker_held(self):
        """moved away again at once after coming back, twice: the second time waits 10 s (1.4.0_Test: the first open is not counted)"""
        self.start(HUD)
        for _ in range(3):
            n = len(self.names())
            self.until(lambda: self.names()[n:].count('post') or (n and self.names()[-1] == 'post'), 5)
            self.k.move(DIALS)
            self.until(lambda: self.names()[-1] == 'window gone', 2)
            self.k.move(HUD)
        n = len(self.names())
        time.sleep(4)
        self.assertEqual(len(self.names()), n)
        self.until(lambda: self.names()[-1] == 'post', 9)

    def test_sport_over_a_route(self):
        """1.4.3_Test (the owner): the song gives way to a CarPlay route, the RPM screen in Sport does not"""
        self.start(HUD)
        self.until(lambda: 'post' in self.names(), 5)
        self.have = 1                                             # Comfort, the song: the arrows
        self.until(lambda: self.names()[-1] == 'window gone', 3)
        self.assertTrue((self.d / 'carplaymenu-widget.release').exists())
        time.sleep(3)
        self.assertEqual(self.log().count('widget: opening'), 1)
        self.cds(3000, 7, mode=1)                                 # Sport on the route: the RPM screen
        self.until(lambda: self.log().count('widget: opening') == 2 and self.names()[-1] == 'post', 5)
        self.assertIn('widget: open: the HUD shows the RPM screen', self.log())
        self.assertFalse((self.d / 'carplaymenu-widget.release').exists())
        self.cds(1500, 7, mode=4)                                 # out of Sport: the arrows again, not the song
        self.until(lambda: self.names()[-1] == 'window gone', 4)
        self.assertTrue((self.d / 'carplaymenu-widget.release').exists())
        self.assertFalse((self.d / 'carplaymenu-widget.alive').exists())
        time.sleep(3)
        self.assertEqual(self.log().count('widget: opening'), 2)
        self.have = 0                                             # the route over: the song
        self.until(lambda: self.log().count('widget: opening') == 3 and self.names()[-1] == 'post', 6)

    def test_sport_switch_off_on_a_route(self):
        """"스포츠 모드 시 인디케이터" off: the route keeps the HUD in Sport"""
        self.start(HUD)
        (self.d / 'hud_route_sport_off').write_text('1')
        self.until(lambda: 'in Sport: yes, over a route: no' in self.log(), 4)
        self.until(lambda: 'post' in self.names(), 5)
        self.have = 1
        self.cds(3000, 7, mode=1)
        self.until(lambda: self.names()[-1] == 'window gone', 3)
        time.sleep(3)
        self.assertEqual(self.log().count('widget: opening'), 1)

    def test_always_on_a_route(self):
        """the everyday screen "시프트 인디케이터": a route has the HUD in Comfort, the RPM screen in Sport"""
        self.start(HUD)
        (self.d / 'hud_widget_rpm').write_text('1')
        self.until(lambda: 'the RPM screen always (menu)' in self.log(), 4)
        self.cds(1500, 5, mode=4)
        self.until(lambda: 'post' in self.names(), 5)
        self.have = 1
        self.until(lambda: self.names()[-1] == 'window gone', 3)
        self.assertTrue((self.d / 'carplaymenu-widget.release').exists())
        time.sleep(3)
        n = self.log().count('widget: opening')
        self.cds(3000, 7, mode=1)
        self.until(lambda: self.log().count('widget: opening') == n + 1 and self.names()[-1] == 'post', 5)
        self.cds(1500, 7, mode=4)
        self.until(lambda: self.names()[-1] == 'window gone', 4)

    def test_route_set_in_sport_then_comfort(self):
        """a route set while in Sport: the RPM screen stays; Comfort later gives the HUD to the route"""
        self.start(HUD)
        self.cds(3000, 7, mode=1)
        self.until(lambda: 'open: the HUD shows the RPM screen' in self.log() and 'post' in self.names(), 6)
        self.have = 1
        time.sleep(3)
        self.assertNotIn('window gone', self.names())
        self.cds(1500, 7, mode=4)
        self.until(lambda: self.names()[-1] == 'window gone', 4)
        self.assertTrue((self.d / 'carplaymenu-widget.release').exists())

    def test_sport_with_the_widget_off(self):
        """1.4.5_Test (the owner): OFF: nothing in Comfort, the RPM screen in Sport, route or not"""
        self.start(HUD, widget=False)
        self.cds(1500, 5, mode=4)
        time.sleep(4)
        self.assertEqual(self.names(), [])
        self.mode = 1
        self.until(lambda: self.names()[-1:] == ['post'], 4)
        self.assertIn('widget: open: the HUD shows the RPM screen', self.log())
        self.have = 1                                             # a route in Sport: stays
        time.sleep(3)
        self.assertNotIn('window gone', self.names())
        self.mode = 4                                             # Comfort: the arrows
        self.until(lambda: self.names()[-1] == 'window gone', 4)
        self.assertTrue((self.d / 'carplaymenu-widget.release').exists())
        self.have = 0                                             # no route, Comfort: still nothing
        n = len(self.names())
        time.sleep(4)
        self.assertEqual(len(self.names()), n)

    def test_the_two_sport_switches(self):
        """1.4.5_Test: the route's off: the RPM screen without a route, the arrows with one"""
        self.start(HUD, widget=False)
        (self.d / 'hud_route_sport_off').write_text('1')
        self.cds(3000, 7, mode=1)
        self.until(lambda: self.names()[-1:] == ['post'], 6)
        self.have = 1
        self.until(lambda: self.names()[-1] == 'window gone', 4)
        self.assertTrue((self.d / 'carplaymenu-widget.release').exists())
        self.have = 0
        self.until(lambda: self.log().count('widget: opening') == 2 and self.names()[-1] == 'post', 6)
        (self.d / 'hud_sport_rpm_off').write_text('1')            # all three off
        self.until(lambda: self.names()[-1] == 'window gone' and 'widget: off (menu)' in self.log(), 4)

    def test_guard_turns_everything_off(self):
        """the last boot ended with the widget on the HUD: the Sport rows go off too"""
        self.start(HUD, live=True)
        self.cds(3000, 7, mode=1)
        self.until(lambda: 'GUARD: the last boot' in self.log(), 3)
        time.sleep(3)
        self.assertEqual(self.names(), [])
        for f, there in (('hud_widget', 0), ('hud_sport_rpm_off', 1), ('hud_route_sport_off', 1), ('widget_failed', 1), ('widget_live', 0)):
            self.assertEqual((self.d / f).exists(), bool(there), f)

    def test_route_while_waiting(self):
        self.start(HUD)
        self.until(lambda: 'post' in self.names(), 5)
        self.k.move(DIALS)
        self.until(lambda: self.names()[-1] == 'window gone', 2)
        self.have = 1
        self.until(lambda: (self.d / 'carplaymenu-widget.release').exists(), 2)
        self.assertFalse((self.d / 'carplaymenu-widget.alive').exists())
        self.assertIn("a CarPlay route: the KOMBI's own arrows", self.log())

    def test_upshift_in_the_log(self):
        """1.4.4_Test: 3rd to 4th in Sport over the blinking: every value from 3 s before to 2 s after, the blinking off at the shift"""
        self.start(HUD)
        t0 = time.monotonic()

        def feed():
            while self.on:
                ms = int((time.monotonic() - t0) * 1000) - 5000
                rpm = 3000 if ms < -4000 else 3000 + (ms + 4000) if ms < 0 else max(7000 - ms * 6, 5540) if ms < 300 else 5540 + (ms - 300) // 3
                p = self.d / 'cds.new'
                p.write_text(f't={int(time.monotonic() * 1000) & 0x7fffffff}\nrpm={min(rpm, 6400)}\ngear={7 if ms < 0 else 8}\nmode=2\nend\n')
                p.rename(self.d / 'carplaymenu-cds.state')
                time.sleep(0.1)
        threading.Thread(target=feed, daemon=True).start()
        self.until(lambda: self.log().count('widget: shift 3>4:') >= 4, 12)
        rows = ' '.join(l.split('widget: shift 3>4:')[1] for l in self.log().splitlines() if 'widget: shift' in l).split()
        rows = [(int(a), b, c) for a, b, c in zip(rows[::3], rows[1::3], rows[2::3])]
        self.assertGreater(len(rows), 40)
        self.assertLess(rows[0][0], -2000)
        self.assertGreater(rows[-1][0], 1700)
        self.assertTrue(any(c == '3b' for _, _, c in rows))
        # 1.4.6: off when the RPM falls (100 rpm in 100 ms, RpmTrack kFall), not at the gear: the fed RPM stays at its 6400 top until
        # about 100 ms after the shift and the first lower value may be only a little lower, depending on when the feed's 100 ms steps
        # fall (6400 and 6304 still blinking: seen in Actions runs). From a clear fall on, no frame may blink
        fallen = [r for r in rows if 0 <= r[0] < 500 and int(r[1].split('/')[0]) < 6250]
        self.assertTrue(fallen)
        self.assertFalse([r for r in fallen if r[2].endswith('b')])
        self.assertTrue(any(c == '4b' for ms, _, c in rows if ms > 1000))  # climbing in 4th

    # ---- the menu's USB rows without CarPlay (1.4.3_Test, usbService) ----
    def ask(self, act, age=0):
        (self.d / 'carplaymenu-usbreq').write_text('USB1 %d %s\n' % ((int(time.monotonic() * 1000) - age) & 0xffffffff, act))

    def spawned(self):
        f = self.d / 'spawned'
        return f.read_text() if f.exists() else ''

    def test_usb_without_carplay(self):
        """taken only after mm-ipod's turn, also with the widget off in the menu"""
        self.start(HUD, carplay=False)
        (self.d / 'hud_widget').unlink()
        time.sleep(0.5)
        self.ask('copy')
        time.sleep(0.8)
        self.assertEqual(self.spawned(), '')
        self.until(self.spawned, 2)
        first, env = self.spawned().split('\n', 1)
        self.assertRegex(first, r'^/bin/ksh ksh /\S+/Plugins/CarPlayMenu/usb\.sh copy widget$')
        self.assertIn('PATH=', env)
        self.assertNotRegex(env, r'(?m)^(CPM_|LD_PRELOAD)')       # else ksh would run the widget's loop itself
        self.assertFalse((self.d / 'carplaymenu-usbreq').exists())

    def test_usb_old_and_odd_requests_left(self):
        self.start(HUD, carplay=False)
        for act, age in (('copy', 11000), ('format', 2000), ('copyx', 2000)):
            self.ask(act, age)
            time.sleep(0.7)
        self.assertEqual(self.spawned(), '')

    def test_usb_in_safe_mode(self):
        """safe mode: the USB rows alone, nothing on the HUD"""
        self.start(HUD, args=('safe',))
        self.cds(2500, 7, mode=1)
        self.ask('update')
        self.until(lambda: 'usb.sh update widget' in self.spawned(), 4)
        time.sleep(1)
        self.assertEqual(self.names(), [])


if __name__ == '__main__':
    unittest.main()
