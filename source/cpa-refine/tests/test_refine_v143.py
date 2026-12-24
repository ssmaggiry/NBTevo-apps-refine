"""CPA Refine 1.4.3_Test (the car, 2026-12-23): with "HUD 길 안내" off the menu's USB rows, the song and the widget still work: mm-ipod is
always linked, and rgkombi.cpp draws no arrows without the switch."""
import subprocess
import sys
import tempfile
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import test_cc_live as rgk  # noqa: E402  (its harness takes the song's 0x5001 too)


class Source(unittest.TestCase):
    def test_mm_ipod_always_linked(self):
        b = (ROOT / 'plugin/boot.sh').read_text()
        self.assertIn('\nrelink mm-ipod /opt/conn/bin/carplay/mm-ipod bin/mm-ipod\n', b)
        c = (ROOT / 'src/cpm.cpp').read_text()
        toggle = c.split('bool toggle(int i) {')[1].split('\n}\n')[0]
        self.assertNotIn('routeGuidanceOff();', toggle.split('if (kHudOnly) {')[1].split('return true;')[0])
        self.assertIn('if (kHudOnly && !g_options[OPT_HUD].on)\n    routeGuidanceOn();', c)

    def test_relink_without_the_switch(self):
        """boot.sh's relink itself: linked without hud_guidance, not without the copied binary"""
        b = (ROOT / 'plugin/boot.sh').read_text()
        fn = b[b.index('relink() {'):b.index('\n}\n', b.index('relink() {')) + 3].replace('ln -sP', 'ln -s')
        d = Path(tempfile.mkdtemp())
        (d / 'mm-ipod').write_text('x')
        run = lambda: subprocess.run(['sh', '-c', f'D={d}; log() {{ :; }}\n{fn}\nrelink mm-ipod {d}/sys bin/mm-ipod'])
        run()
        self.assertFalse((d / 'sys').is_symlink())
        (d / 'bin').mkdir()
        (d / 'bin/mm-ipod').write_text('x')
        run()
        self.assertTrue((d / 'sys').is_symlink())


class GuidanceOff(rgk.RgKombi):
    def test_no_arrows_but_the_song(self):
        """"HUD 길 안내" off: nothing to the KOMBI, no route in the widget's state file, the song in it"""
        shm = Path('/dev/shmem')
        try:
            shm.mkdir(exist_ok=True)
            (shm / 'carplaymenu-widget.state').unlink(missing_ok=True)
        except OSError:
            self.skipTest('no /dev/shmem here')
        self.addCleanup(lambda: (shm / 'carplaymenu-widget.state').unlink(missing_ok=True))
        (self.cfg / 'hud_guidance').unlink()
        (self.cfg / 'hud_widget').write_text('1')
        self.start()
        self.msg(0x5001, rgk.tlv(0, rgk.tlv(1, b'Song\0')))
        self.msg(0x5202, rgk.maneuver(0, 1, 'Main Street'))
        self.msg(0x5201, rgk.update())
        time.sleep(2.5)
        self.assertEqual(self.k.take(), [])
        s = (shm / 'carplaymenu-widget.state').read_text()
        self.assertIn('have=0\n', s)
        self.assertIn('known=1\ntitle=Song\n', s)


for _n in dir(rgk.RgKombi):  # only this file's own test runs here
    if _n.startswith('test_'):
        setattr(GuidanceOff, _n, None)


if __name__ == '__main__':
    unittest.main()
