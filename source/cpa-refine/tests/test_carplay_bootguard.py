"""The bootloop guard in the CarPlayMenu plugin's boot.sh: failed boots in a row (boot_pending left over) -> safe mode at 2 (CPA Refine 1.3.2_Test, was 3), the plugin
disabled at 2 more while in safe mode (CPA Refine 1.3.2_Test: 2, was 3); a good boot (the plugin deleted boot_pending) resets the count. Runs the real boot.sh with ksh
on folders in a temp dir (CPM_DIR / CPM_PLUGIN_DIR / CPM_LOG); no switch files, so it makes no links."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

BOOT = Path(__file__).resolve().parents[1] / 'plugin/boot.sh'
KSH = shutil.which('ksh')


@unittest.skipUnless(KSH, 'no ksh')
class BootGuard(unittest.TestCase):
    def setUp(self):
        self.tmp = Path(tempfile.mkdtemp())
        self.d = self.tmp / 'carplaymenu'
        self.pl = self.tmp / 'Plugins/CarPlayMenu'
        self.d.mkdir()
        self.pl.mkdir(parents=True)
        (self.pl / 'CarPlayMenu.manifest').write_text('m')
        self.log = self.tmp / 'log'

    def tearDown(self):
        shutil.rmtree(self.tmp)

    def boot(self, good=False, hmi_running=False):
        """One boot: boot.sh, then (good) the plugin deleting boot_pending after its minute. hmi_running: a fake pidin that lists
        HmiMain3D (boot.sh run by the installer on a running unit)."""
        env = dict(os.environ, CPM_DIR=str(self.d), CPM_PLUGIN_DIR=str(self.pl), CPM_LOG=str(self.log))
        if hmi_running:
            bin_ = self.tmp / 'bin'
            bin_.mkdir(exist_ok=True)
            (bin_ / 'pidin').write_text('#!/bin/sh\necho "  12345   1 /opt/hmi/bin/HmiMain3D  10r RUNNING"\n')
            (bin_ / 'pidin').chmod(0o755)
            env['PATH'] = f'{bin_}:{env["PATH"]}'
        subprocess.run([KSH, str(BOOT)], env=env, check=True)
        if good:
            (self.d / 'boot_pending').unlink(missing_ok=True)

    def strikes(self):
        return int((self.d / 'boot_strikes').read_text())

    def safe(self):
        return (self.d / 'safe_mode').exists()

    def enabled(self):
        return (self.pl / 'CarPlayMenu.manifest').exists()

    def test_good_boots_never_trip(self):
        for _ in range(5):
            self.boot(good=True)
        self.assertEqual(self.strikes(), 0)
        self.assertFalse(self.safe())
        self.assertTrue(self.enabled())

    def test_one_failed_boot_changes_nothing(self):
        self.boot()                 # failed (boot_pending left)
        self.boot(good=True)
        self.assertEqual(self.strikes(), 1)
        self.boot(good=True)
        self.assertEqual(self.strikes(), 0)
        self.assertFalse(self.safe())
        self.assertTrue(self.enabled())

    def test_two_failed_boots_safe_mode(self):  # CPA Refine 1.3.2_Test: 2 in a row (was 3)
        for _ in range(2):
            self.boot()
        self.assertFalse(self.safe())
        self.boot(good=True)        # sees the 2nd failure
        self.assertTrue(self.safe())
        self.assertTrue(self.enabled())
        self.assertIn('SAFE MODE', self.log.read_text())
        self.boot(good=True)        # safe mode is sticky across good boots
        self.assertTrue(self.safe())

    def test_failing_in_safe_mode_disables_plugin(self):
        (self.d / 'safe_mode').write_text('1')
        for _ in range(2):
            self.boot()
        self.assertTrue(self.enabled())
        self.boot()
        self.assertFalse(self.enabled())
        self.assertTrue((self.pl / 'CarPlayMenu.manifest.disabled').exists())
        self.assertFalse((self.d / 'boot_pending').exists())   # disabled plugin: nobody would delete it

    def test_restart_to_apply_is_not_a_failure(self):
        # the plugin's onRestart deletes boot_pending and safe_mode before rebooting
        (self.d / 'safe_mode').write_text('1')
        self.boot()
        (self.d / 'boot_pending').unlink()
        (self.d / 'safe_mode').unlink()
        self.boot(good=True)
        self.assertEqual(self.strikes(), 0)
        self.assertFalse(self.safe())

    def test_run_while_hmi_is_up_is_not_a_boot(self):
        self.boot(good=True)        # a good boot: count 0, boot_pending gone after the plugin's minute
        self.boot(hmi_running=True)  # the installer's relink
        self.assertFalse((self.d / 'boot_pending').exists())
        self.assertEqual(self.strikes(), 0)
        self.assertIn('not a boot', self.log.read_text())
        self.boot(good=True)
        self.assertEqual(self.strikes(), 0)

    def test_hud_only_guards_too(self):
        # CPA Refine 1.3.2_Test: the G30 build's HUD-only menu is started at every boot (the car is coded for apps), so the guard runs
        # for it too (until 1.2.0 hud_only skipped it: 1.3.1_Test's resets went on to the unit's own ResetBasicState)
        (self.pl / 'hud_only').write_text('1')
        for _ in range(3):
            self.boot()
        self.assertTrue(self.safe())
        self.assertTrue(self.enabled())

    def test_v1502_kept_logs_turn_at_boot(self):
        # v1.5.02: the logs kept on the disk ($D/logs): at a boot x.log -> x.log.1 -> ... -> x.log.4 (four kept), boot.sh's lines also
        # go to the new carplaymenu.log; a run while the HMI is up turns nothing
        k = self.d / 'logs'
        self.boot(good=True)
        self.assertIn('boot.sh: start', (k / 'carplaymenu.log').read_text())
        (k / 'carplaymenu-update.log').write_text('update 1\n')
        for i in range(1, 7):
            (k / 'carplaymenu-usb.log').write_text('usb %d\n' % i)
            self.boot(good=True)
            self.assertEqual((k / 'carplaymenu-usb.log.1').read_text(), 'usb %d\n' % i)
            self.assertFalse((k / 'carplaymenu-usb.log').exists())
        self.assertEqual([(k / ('carplaymenu-usb.log.%d' % n)).read_text() for n in (1, 2, 3, 4)],
                         ['usb 6\n', 'usb 5\n', 'usb 4\n', 'usb 3\n'])                 # usb 1, 2 gone: four kept
        self.assertEqual((k / 'carplaymenu-update.log.4').read_text(), 'update 1\n')
        self.assertEqual(sorted(p.name for p in k.iterdir() if p.name.startswith('carplaymenu.log')),
                         ['carplaymenu.log', 'carplaymenu.log.1', 'carplaymenu.log.2', 'carplaymenu.log.3', 'carplaymenu.log.4'])
        (k / 'carplaymenu-usb.log').write_text('usb 4\n')
        self.boot(hmi_running=True)  # the installer's relink: nothing turned
        self.assertEqual((k / 'carplaymenu-usb.log').read_text(), 'usb 4\n')
        self.assertEqual((k / 'carplaymenu-usb.log.1').read_text(), 'usb 6\n')
        self.assertIn('not a boot', (k / 'carplaymenu.log').read_text())

    def test_v136_short_boot_takes_no_place(self):
        # CPA Refine 1.3.6 (the owner, 2026-12-21): a boot that did not run a minute (boot_pending left: an iDrive restart right
        # after a start) does not turn the kept logs; the next boot goes on in the same files after a "--- next boot" line
        k = self.d / 'logs'
        started = self.tmp / 'widget.started'
        os.environ['CPM_WIDGET_STARTED'] = str(started)
        try:
            self.boot(good=True)
            (k / 'carplaymenu-usb.log').write_text('drive\n')
            (k / 'cpa-widget.log').write_text('widget drive\n')
            self.boot()                     # the drive's boot was good: turned; this one is short
            self.assertEqual((k / 'carplaymenu-usb.log.1').read_text(), 'drive\n')
            self.assertFalse(started.exists())
            (k / 'carplaymenu-usb.log').write_text('restart 1\n')
            for _ in range(3):              # three quick restarts: nothing turned
                self.boot()
            self.assertEqual((k / 'carplaymenu-usb.log.1').read_text(), 'drive\n')
            self.assertTrue((k / 'carplaymenu-usb.log').read_text().startswith('restart 1\n--- next boot'))
            self.assertIn('--- next boot', (k / 'cpa-widget.log').read_text())
            self.assertTrue(started.exists())           # the widget goes on in its file
            self.assertEqual((k / 'carplaymenu.log').read_text().count('boot.sh: start'), 4)
            (self.d / 'boot_pending').unlink()  # the last one ran its minute: the next boot turns again
            started.unlink()
            self.boot(good=True)
            self.assertIn('restart 1', (k / 'carplaymenu-usb.log.1').read_text())
            self.assertEqual((k / 'carplaymenu-usb.log.2').read_text(), 'drive\n')
            self.assertFalse(started.exists())
        finally:
            del os.environ['CPM_WIDGET_STARTED']

    def test_garbage_count(self):
        (self.d / 'boot_strikes').write_text('x\n')
        self.boot()
        self.boot(good=True)
        self.assertEqual(self.strikes(), 1)


if __name__ == '__main__':
    unittest.main()
