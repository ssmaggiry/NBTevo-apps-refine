"""CPA Refine 1.2.0: the CarPlay voice patch (src/probe.cpp voiceMake / voiceCheck) and boot.sh's link step.

- libcpprobe.so built for the host as a program (its constructor runs before main, as under LD_PRELOAD of /bin/cat on the car).
- An unknown file is never patched and leaves no copy.
- With CPA_TEST_CONNECTIVITY=<the car's original Connectivity> (not in the repository: BMW firmware files are not committed) the real
  patch is made: one word (the TurnByTurn beq -> nop), checked byte for byte; 1.1.6's copy (also the duck level) is refused by check.
"""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

SRC = Path(__file__).resolve().parent.parent / 'src'
OFF, FROM, TO = 0x4FC44C, bytes([0x19, 0, 0, 0x0a]), bytes([0, 0, 0xa0, 0xe1])
DUCK = [(0x504604, bytes([0x0a, 0x7b, 0x9d, 0xed]), bytes([0x00, 0x7b, 0xb7, 0xee])),
        (0x504608, bytes([0x02, 0x7b, 0x8d, 0xed]), bytes([0x0a, 0x7b, 0x8d, 0xed]))]


class VoiceTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        main = Path(cls.tmp.name) / 'main.cpp'
        main.write_text('int main() { return 3; }\n')
        cls.exe = Path(cls.tmp.name) / 'probe'
        subprocess.run(['c++', '-std=c++11', '-w', '-DKOMBI_HOST', '-I', str(SRC), '-o', str(cls.exe), str(SRC / 'probe.cpp'),
                        str(main)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_voice(self, mode, src, dst):
        e = dict(os.environ, CPM_VOICE=mode, CPM_VOICE_SRC=str(src), CPM_VOICE_DST=str(dst))
        r = subprocess.run([str(self.exe)], env=e, capture_output=True, text=True, timeout=120)
        self.assertEqual(r.returncode, 0)
        return r.stdout.strip()

    def test_unknown_file_left_alone(self):
        d = Path(tempfile.mkdtemp(dir=self.tmp.name))
        (d / 'Connectivity').write_bytes(b'\0' * 4096)
        out = self.run_voice('make', d / 'Connectivity', d / 'copy')
        self.assertTrue(out.startswith('voice=fail unknown Connectivity'), out)
        self.assertFalse((d / 'copy').exists())
        self.assertFalse((d / 'copy.tmp').exists())
        self.assertTrue(self.run_voice('check', d / 'Connectivity', d / 'copy').startswith('voice=no'))

    def test_missing_env(self):
        e = dict(os.environ, CPM_VOICE='make')
        out = subprocess.run([str(self.exe)], env=e, capture_output=True, text=True).stdout
        self.assertEqual(out.strip(), 'voice=fail CPM_VOICE_SRC and CPM_VOICE_DST are needed')

    @unittest.skipUnless(os.environ.get('CPA_TEST_CONNECTIVITY'), 'CPA_TEST_CONNECTIVITY not set (the car file is not committed)')
    def test_real_patch(self):
        d = Path(tempfile.mkdtemp(dir=self.tmp.name))
        orig = d / 'Connectivity'
        shutil.copy(os.environ['CPA_TEST_CONNECTIVITY'], orig)
        out = self.run_voice('make', orig, d / 'copy')
        self.assertEqual(out, 'voice=ok made: no-destination voice (TurnByTurn check off)')
        a, b = orig.read_bytes(), (d / 'copy').read_bytes()
        diff = [i for i in range(len(a)) if a[i] != b[i]]
        self.assertTrue(diff and all(OFF <= i < OFF + 4 for i in diff), diff)  # one word only, the duck level left as in the factory
        self.assertEqual(b[OFF:OFF + 4], TO)
        self.assertEqual(self.run_voice('check', orig, d / 'copy'), 'voice=ok')
        # 1.1.6's copy (TurnByTurn + duck 1.0): not linked by 1.2.0's boot.sh, the install makes the new one
        c116 = bytearray(b)
        for off, f, t in DUCK:
            c116[off:off + 4] = t
        (d / 'c116').write_bytes(bytes(c116))
        self.assertTrue(self.run_voice('check', orig, d / 'c116').startswith('voice=no the copy is 1.1.6'))
        # the system file already patched: left alone
        out = self.run_voice('make', d / 'copy', d / 'copy2')
        self.assertTrue(out.startswith('voice=fail the system file is already patched'), out)
        out = self.run_voice('make', d / 'c116', d / 'copy2')
        self.assertTrue(out.startswith('voice=fail the system file is already patched'), out)


if __name__ == '__main__':
    unittest.main()
