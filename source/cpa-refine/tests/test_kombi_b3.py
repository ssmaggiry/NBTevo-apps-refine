"""v1.9.03, menu car type "BMW G series" (switch kombi_g) only: the G30 owner's transition check ("B3-B3") in librghook-kombi.so
(src/rghook.c bt, src/rgview.h rg_transition_decide). A new current maneuver waits up to 600 ms for its own distance; the proof is a
distance and its text that come after the change (not "a value other than the old one": a reroute's new first turn at the old one's
18 m never proved itself and the author's clear left a G30's cluster empty for 50 s, 2026-12-10). After 600 ms what came goes out as it
is (RG_TRANS_LATE), never cleared."""
import os
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
HARNESS = r'''
#define RGHOOK_KOMBI 1
#define read rg_read_hook
#define write rg_write_hook
#include "rghook.c"
#undef read
#undef write
extern int open(const char *, int, ...); extern int close(int); extern long write(int, const void *, unsigned long);
extern int unlink(const char *); extern int rename(const char *, const char *); extern int printf(const char *, ...);
extern long strtol(const char *, char **, int);
#include <time.h>
#ifdef __APPLE__
#define HOST_WCT 0x601
#else
#define HOST_WCT 0x241
#endif
static int mac_open(const char *p, int f, ...) { return f ? open(p, HOST_WCT, 0644) : open(p, 0); }
static long mac_write(int fd, const void *b, size_t n) { return write(fd, b, n); }
static u32 fake_ms = 1000;
static int fake_clock(int c, struct rg_ts *t) { (void)c; t->sec = fake_ms / 1000; t->nsec = (long)(fake_ms % 1000) * 1000000L; return 0; }
int spawnle(int m, const char *p, const char *a, ...) { (void)m; (void)p; (void)a; return -1; }
void rgk_kick(void) {}
static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c - 'a' + 10; }
int main(int argc, char **argv) {  // "wait <ms>" or a message id (hex) and its parameters (hex); after each message: the view
  r_open = mac_open; r_write = (long (*)(int, const void *, size_t))mac_write; r_close = close; r_unlink = unlink;
  r_clock = fake_clock;
  inited = 1; logfd = -1;
  for (int i = 1; i + 1 < argc; i += 2) {
    if (argv[i][0] == 'w') { fake_ms += (u32)strtol(argv[i + 1], 0, 10); }
    else {
      static u8 b[4096]; u32 n = 0; const char *h = argv[i + 1];
      for (; h[0] && h[1] && n < sizeof b; h += 2) b[n++] = (u8)(hexv(h[0]) << 4 | hexv(h[1]));
      on_rg((u32)strtol(argv[i], 0, 16), b, n);
    }
    struct rg_view v; memset(&v, 0, sizeof v);
    int got = rg_view_get(&v);
    printf("VIEW got=%d idx=%u known=%u nl=%u dist=%u pending=%u ready=%u age=%u\n", got, v.index, v.known, v.nl, v.dist,
           v.transition_pending, v.transition_ready, v.transition_age);
  }
  return 0;
}
'''


def tlv(pid, v):
    return struct.pack('>HH', len(v) + 4, pid) + v


def maneuver(idx, dist, text):
    return (tlv(0, struct.pack('>H', 0x0F0E)) + tlv(1, struct.pack('>H', idx)) + tlv(2, (text + 'm').encode() + b'\0') + tlv(3, b'\x02')
            + tlv(4, b'IC\0') + tlv(5, struct.pack('>I', dist)) + tlv(6, text.encode() + b'\0') + tlv(7, b'\x02'))


def update(cur, dist=None, show=None):
    m = tlv(0, struct.pack('>H', 0x0F0E)) + tlv(1, b'\x01') + tlv(13, b''.join(struct.pack('>H', i) for i in cur))
    if dist is not None:
        m += tlv(10, struct.pack('>I', dist)) + tlv(11, str(dist).encode() + b'\0') + tlv(12, b'\x02')
    if show is not None:
        m += tlv(18, bytes([show]))
    return m


class KombiB3(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not shutil.which('clang'):
            raise unittest.SkipTest('clang not found')
        cls.tmp = tempfile.TemporaryDirectory(prefix='b3-')
        d = Path(cls.tmp.name)
        (d / 'h.c').write_text(HARNESS)
        cls.exe = d / 'h'
        subprocess.run(['clang', '-w', '-I', str(ROOT / 'src'), '-o', str(cls.exe), str(d / 'h.c')], check=True)
        (d / 'cfg').mkdir()
        (d / 'cfg' / 'kombi_g').write_text('1')

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def views(self, *steps):
        args = [str(self.exe)]
        for a, b in steps:
            args += [a, b] if a == 'w' else ['%x' % a, b.hex()]
        d = Path(self.tmp.name)
        out = subprocess.run(args, check=True, capture_output=True, text=True,
                             env=dict(os.environ, RGHOOK_CFG=str(d / 'cfg'), RGHOOK_PPS=str(d / 'rg'))).stdout
        return [dict(kv.split('=') for kv in l.split()[1:]) for l in out.splitlines() if l.startswith('VIEW')]

    def test_reroute_with_the_same_distance(self):
        """the G30's 14:38:32: maneuver 24 at 18 m, then a new list from 0 (same 18 m) with its lanes off: ready once its distance
        came after the change, though the value is the old one's"""
        v = self.views((0x5202, maneuver(24, 18, '18')), (0x5201, update([24], 18, 0)),
                       (0x5202, maneuver(0, 18, '18')), (0x5201, update([0, 1, 2])),
                       ('w', '30'), (0x5201, update([0, 1, 2], None, 0)), ('w', '20'), (0x5201, update([0, 1, 2], 18, 0)))
        self.assertEqual((v[3]['idx'], v[3]['pending'], v[3]['ready']), ('0', '1', '0'))   # the change: waits
        self.assertEqual(v[5]['ready'], '0')                                               # lanes off, no distance yet
        self.assertEqual(v[7]['ready'], '1')                                               # its distance after it: proved

    def test_distance_in_the_changing_message_is_not_proof(self):
        """the distance in the message that changes the maneuver may still be the old one's: proof from the next message only"""
        v = self.views((0x5202, maneuver(3, 400, '400')), (0x5202, maneuver(4, 90, '90')), (0x5201, update([3], 400, 0)),
                       (0x5201, update([4, 5], 90, 0)), ('w', '100'), (0x5201, update([4, 5], 85, 0)))
        self.assertEqual((v[3]['pending'], v[3]['ready']), ('1', '0'))
        self.assertEqual(v[5]['ready'], '1')

    def test_decide_late_not_clear(self):
        """rg_transition_decide: waiting under 600 ms, after it RG_TRANS_LATE (sent as it is), shown or not; never RG_TRANS_CLEAR"""
        src = (ROOT / 'src' / 'rgview.h').read_text()
        self.assertIn('{7,4,120,120,600,250,5000,0,50000,8000,256,1,1,2}', src)   # CPA Refine 1.1.0: D1 / D2 longer; the G30 values, the composite fallback on
        d = Path(self.tmp.name)
        (d / 'dec.c').write_text(r'''
#include <stdio.h>
#include "rgview.h"
int main(void) {
  struct rg_view v = {0}; v.active = 1; v.rs = 1; v.transition_pending = 1; v.index = 2; v.lane_epoch = 1;
  int r[6]; v.transition_age = 100; r[0] = rg_transition_decide(&v, 1, 1, 1); r[1] = rg_transition_decide(&v, 0, 1, 1);
  v.transition_age = 600; r[2] = rg_transition_decide(&v, 1, 1, 1); r[3] = rg_transition_decide(&v, 0, 1, 1);
  v.transition_ready = 1; r[4] = rg_transition_decide(&v, 1, 1, 1);
  v.transition_ready = 0; v.transition_pending = 0; r[5] = rg_transition_decide(&v, 1, 1, 1);
  printf("%d %d %d %d %d %d\n", r[0], r[1], r[2], r[3], r[4], r[5]); return 0; }
''')
        subprocess.run(['clang', '-w', '-I', str(ROOT / 'src'), '-o', str(d / 'dec'), str(d / 'dec.c')], check=True)
        out = subprocess.run([str(d / 'dec')], check=True, capture_output=True, text=True).stdout.split()
        self.assertEqual(out, ['1', '1', '3', '3', '0', '0'])  # WAIT, WAIT, LATE, LATE, PASS, PASS

    def test_worker_sends_late(self):
        src = (ROOT / 'src' / 'rgkombi.cpp').read_text()
        self.assertNotIn('ambiguous transition timeout; cleared', src)
        self.assertIn('RG_TRANS_LATE', src)


if __name__ == '__main__':
    unittest.main()
