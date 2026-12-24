"""CPA Refine 1.1.0 - 1.1.4: the song title on the KOMBI's street line (kombi.h songSet, songNow and their helpers; 1.1.1: shown
once, scrolling when too wide), the lane arrows' order (the highlighted way last), the roundabout's exit as "N시 방향" (1.1.1), and the
HUD-only menu (tools/refine_menu.py) against src/cpm.cpp's ids."""
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / 'src'
HARNESS = r'''
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include "kombi.h"
// stdin: one command a line
//   set <now>|<title>|<artist>      kombi::songSet, then "SONG steps total [text]"
//   at <now>                         kombi::songNow
//   round <type> <angle>|<road>      manOf: the street line of a roundabout
//   lanes <status/hl/a,a;...>        manOf on a G series: each lane's codes as sent
//   width <digits>
int main() {
  kombi::gSeries() = true;
  char line[512];
  while (fgets(line, sizeof line, stdin)) {
    line[strcspn(line, "\n")] = 0;
    char *b1 = strchr(line, '|'), *b2 = b1 ? strchr(b1 + 1, '|') : 0;
    if (b1) *b1 = 0;
    if (b2) *b2 = 0;
    if (!strncmp(line, "set ", 4)) {
      kombi::songSet(b1 + 1, b2 ? b2 + 1 : "", (unsigned)atoi(line + 4));
      printf("SONG %u %u [%s]\n", kombi::g_song.steps, kombi::g_song.start ? kombi::songTotalMs() : 0, kombi::g_song.text);
    } else if (!strncmp(line, "at ", 3)) {
      const char *s = kombi::songNow((unsigned)atoi(line + 3));
      printf("NOW [%s]\n", s ? s : "-");
    } else if (!strncmp(line, "round ", 6)) {
      static rg_view v; memset(&v, 0, sizeof v);
      int a = 0; sscanf(line + 6, "%u %d", &v.type, &a); v.angle = a;
      v.dist = 300; strcpy(v.dist_s, "300 m"); strcpy(v.road, b1 + 1);
      static kombi::Man m; kombi::manOf(v, m);
      printf("ROUND %d [%s]\n", m.dir, m.road);
    } else if (!strncmp(line, "width ", 6)) {
      kombi::g_roadDigits = (unsigned)atoi(line + 6);
      printf("OK\n");
    } else if (!strncmp(line, "lanes ", 6)) {
      static rg_view v; memset(&v, 0, sizeof v);
      v.type = 1; v.dist = 300; strcpy(v.dist_s, "300 m"); strcpy(v.road, "x");
      for (char *q = line + 6; *q && v.nl < 8;) {
        rg_lane &L = v.lanes[v.nl++]; L.status = (unsigned)strtol(q, &q, 10); q++; L.hl = (int)strtol(q, &q, 10); q++;
        while (*q && *q != ';') { L.ang[L.na++] = (int)strtol(q, &q, 10); if (*q == ',') q++; }
        if (*q == ';') q++;
      }
      static kombi::Man m; kombi::manOf(v, m);
      printf("LANES");
      for (unsigned i = 0; i < m.lanes.n; i++) {
        unsigned char c[5]; unsigned n = kombi::laneCodes(m.lanes, i, c);
        printf(" ");
        for (unsigned j = 0; j < n; j++) printf(j ? ",%d" : "%d", c[j]);
      }
      printf("\n");
    }
    fflush(stdout);
  }
}
'''


class RefineKombi(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        src = Path(cls.tmp.name) / 'h.cpp'
        src.write_text(HARNESS)
        cls.exe = Path(cls.tmp.name) / 'h'
        subprocess.run(['c++', '-std=c++11', '-w', '-DKOMBI_HOST', '-I', str(SRC), '-o', str(cls.exe), str(src)], check=True)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def run_h(self, *lines):
        r = subprocess.run([str(self.exe)], input='\n'.join(lines) + '\n', capture_output=True, text=True, timeout=20)
        return r.stdout.splitlines()

    def test_short_song_whole_for_5s(self):
        out = self.run_h('set 1000|Hello|Adele', 'at 5999', 'at 6001')
        self.assertEqual(out[0], 'SONG 0 5000 [Hello - Adele]')
        self.assertEqual(out[1], 'NOW [Hello - Adele]')
        self.assertEqual(out[2], 'NOW [-]')

    def test_long_song_holds_scrolls_once_and_goes(self):
        # 1.1.1: the start 3 s, then a character every 0.7 s until the end is in the field (14 digits), the end 1.5 s, then nothing
        out = self.run_h('set 1000|Bohemian Rhapsody (Remastered 2011)|Queen')
        steps = int(out[0].split()[1])
        self.assertEqual(out[0], 'SONG %d %d [Bohemian Rhapsody - Queen]' % (steps, 3000 + (steps - 1) * 700 + 1500))
        self.assertGreater(steps, 0)
        end = 1000 + 3000 + (steps - 1) * 700
        out = self.run_h('set 1000|Bohemian Rhapsody (Remastered 2011)|Queen', 'at 1000', 'at 3999', 'at 4000', 'at 4700',
                         'at %d' % end, 'at %d' % (end + 1499), 'at %d' % (end + 1500), 'at %d' % (end + 5000))
        self.assertTrue(out[1].startswith('NOW [Bohemian'), out[1])
        self.assertEqual(out[1], out[2])                      # held 3 s
        self.assertTrue(out[3].startswith('NOW [ohemian'), out[3])
        self.assertTrue(out[4].startswith('NOW [hemian'), out[4])
        self.assertTrue(out[5].endswith('Queen]'), out[5])    # the end in the field
        self.assertEqual(out[5], out[6])                      # held 1.5 s
        self.assertEqual(out[7:], ['NOW [-]', 'NOW [-]'])     # once: not again

    def test_hangul_loses_spaces_latin_keeps_them(self):
        out = self.run_h('width 20', 'set 1000|버스 안에서 (Feat. 김현숙)|스키조', 'set 1000|NO PAIN|실리카겔')
        self.assertEqual(out[1], 'SONG 0 5000 [버스안에서 - 스키조]')
        self.assertEqual(out[2], 'SONG 0 5000 [NO PAIN - 실리카겔]')

    def test_wide_hangul_scrolls_without_ellipsis(self):
        out = self.run_h('set 1000|아주 아주 긴 노래 제목입니다 정말로 길어요|가수', 'at 1000')
        self.assertTrue(out[0].startswith('SONG '), out[0])
        self.assertGreater(int(out[0].split()[1]), 0)
        self.assertNotIn('…', out[1])
        self.assertTrue(out[1].startswith('NOW [아주아주'), out[1])

    def test_roundabout_exit_as_clock(self):
        # Naver Map 2026-12-16 19:52 KST: type 19 with the exit angle 180 = 6 o'clock; -90 = 9; 90 = 3; 60 = 2; no angle: the street
        out = self.run_h('width 20', 'round 19 180|가로', 'round 6 -90|가로', 'round 6 90|x', 'round 7 60|', 'round 6 0|가로')
        self.assertEqual(out[1:], ['ROUND 15 [6시 방향 가로]', 'ROUND 15 [9시 방향 가로]', 'ROUND 15 [3시 방향 x]',
                                   'ROUND 15 [2시 방향]', 'ROUND 15 [가로]'])

    def test_highlighted_way_last(self):
        # KakaoNavi 2026-12-16: U-turn (highlighted) + left; straight + left with left highlighted; a lane not to take as it was
        out = self.run_h('lanes 1/-180/-90;0/1000/0;0/1000/0', 'lanes 1/-90/0;0/1000/90')
        self.assertEqual(out[0], 'LANES 6,8 1 1')
        self.assertEqual(out[1], 'LANES 1,6 7')


class RefineMenu(unittest.TestCase):
    def test_menu_ids_match_the_plugin(self):
        sys.path.insert(0, str(ROOT / 'tools'))
        import refine_menu
        xml = refine_menu.build()
        cpm = (SRC / 'cpm.cpp').read_text()
        self.assertFalse(hasattr(refine_menu, 'IDLE'))  # 1.1.1: the song tests are out (1.1.4: their lists too)
        self.assertNotIn('action="602"', xml)
        texts = (refine_menu.TEXT_STATUS, refine_menu.TEXT_HINT, refine_menu.TEXT_VERSION, refine_menu.TEXT_VERSION_MAIN,
                 refine_menu.TEXT_BLANK_MAIN)
        for t in texts:
            self.assertIn('raDataModel id="%d"' % t, xml)
        self.assertIn('kTextStatus = %d, kTextHint = %d, kTextVersion = %d, kTextVersionMain = %d' % texts[:4], cpm)
        self.assertIn('kTextBlankMain = %d' % refine_menu.TEXT_BLANK_MAIN, cpm)
        for a in (8, 242, 147, 151, 155):
            self.assertIn('action="%d"' % a, xml)
        # 1.1.4: the bar test is out of the menu and the plugin
        self.assertNotIn('action="660"', xml)
        self.assertNotIn('kombi_bar_test', cpm)
        self.assertNotIn('거리 막대 시험', xml)
        self.assertIn('text="CarPlay Advanced"', xml)
        self.assertIn('text="Update &amp; Logs"', xml)
        self.assertIn('text="CarPlay logs 수집"', xml)  # 1.1.2
        self.assertIn('text="logs를 USB로 복사"', xml)
        self.assertNotIn('카플레이 로그 수집', xml)
        # 1.1.4: the version is the main page's last row, under an empty line (as TaxiMeter's page); 1.2.0 - 1.3.3: two empty lines;
        # 1.3.4 - 1.3.5: one (1.3.2 had added a row, the version went to page 2); 1.3.6_Test (the car: a line too high): two again,
        # the version is the sixth row, the page's last, as in 1.2.0
        rows = [l.strip() for l in xml.split('<hmiState id="20"')[1].split('</hmiState>')[0].splitlines() if l.strip().startswith('<')]
        items = [r for r in rows if r.startswith(('<button', '<checkbox', '<label'))]
        self.assertEqual(len(items), 6, items)
        self.assertTrue(rows[-4].startswith('<label id="644" model="%d"' % refine_menu.TEXT_BLANK_MAIN), rows)
        self.assertTrue(rows[-3].startswith('<label id="645" model="%d"' % refine_menu.TEXT_BLANK_MAIN), rows)
        self.assertTrue(rows[-2].startswith('<label id="643" model="%d"' % refine_menu.TEXT_VERSION_MAIN), rows)
        self.assertIn('usb::setText(usb::kTextBlankMain, " ");', cpm)
        self.assertEqual((ROOT / 'plugin' / 'CarPlayMenu-hud.xml').read_text(), xml, 'run build.sh')

    def test_copy_and_update_untick_after_a_run(self):
        """1.1.4 (the owner, 2026-12-16): the copy's and the update's tick goes off 2 s after a success, as TaxiMeter's rows"""
        cpm = (SRC / 'cpm.cpp').read_text()
        body = cpm[cpm.index('  if (st == 2 && g_app) {'):]
        body = body[:body.index('  return 0;\n}')]
        self.assertIn('usleep(kind == 2 ? 5000000 : 2000000);', body)
        self.assertNotIn('if (kind != 2)\n      return 0;', body)
        self.assertIn('g_app->updateModel(model, false);', body)


if __name__ == '__main__':
    unittest.main()


# KakaoNavi's order (2026-12-16 13:02 KST): the coming maneuver's lane set and "showing" on come just before the maneuver changes,
# under the lane reference it had all along (0); CPA Refine 1.1.0 takes them as the new maneuver's (rghook.c kk_*)
sys.path.insert(0, str(Path(__file__).resolve().parent))
import time  # noqa: E402
import test_ic01  # noqa: E402,F401  (the host clock for rghook)
from test_ic01 import man, upd  # noqa: E402
import test_cc_live as _cc  # noqa: E402
from test_rghook_lanes import lane, lanes_msg  # noqa: E402


class KakaoLanes(_cc.RgKombi):
    def test_lanes_before_the_maneuver_are_its_own(self):
        (self.cfg / 'debug_log').write_text('1')
        self.start()
        for j in range(3):
            self.msg(0x5202, man(23 + j, j))
        self.msg(0x5201, upd(23, 0, 3900, 0, 'off'))
        time.sleep(0.9)
        for j in range(3):
            self.msg(0x5202, man(25 + j, j))
        self.msg(0x5204, lanes_msg(0, lane(0, 1, [0], -90), lane(1, 0, [90])))
        self.msg(0x5201, upd(23, 0, 3900, 0))
        self.msg(0x5201, upd(25, 507, 3900, 0))
        for d in (500, 494, 488, 482):
            time.sleep(0.4)
            self.msg(0x5201, upd(25, d, 3900, 0))
        time.sleep(1.5)
        log = self.logtext()
        self.assertIn('CPA Refine lanes: set 0 came', log, log[-3000:])
        self.assertRegex(log, r'idx=25 metres=4\d\d lanes=2', log[-3000:])


class NaverLanes(_cc.RgKombi):
    def test_new_maneuver_distance_does_not_drop_its_lanes(self):
        # CPA Refine 1.1.1 (Naver Map, 2026-12-16 19:51-20:03 KST): the next maneuver and its lanes come at the turn with the old
        # distance (7 m), its own (312 m) a second later; the lanes were dropped as "moving away"
        (self.cfg / 'debug_log').write_text('1')
        self.start()
        for j in range(3):
            self.msg(0x5202, man(23 + j, j))
        self.msg(0x5201, upd(23, 300, 3900, 0))
        time.sleep(0.9)
        for j in range(3):
            self.msg(0x5202, man(26 + j, j))
        self.msg(0x5204, lanes_msg(1, lane(0, 2, [-90], -180), lane(1, 0, [0]), lane(2, 0, [0])))
        self.msg(0x5201, upd(26, 7, 3900, 1))
        time.sleep(1.0)
        for d in (312, 305, 298, 290):
            self.msg(0x5201, upd(26, d, 3900, 1))
            time.sleep(0.4)
        time.sleep(1.0)
        log = self.logtext()
        self.assertNotIn('moving away', log, log[-3000:])
        self.assertIn("LaneFix: the new maneuver's own distance", log, log[-3000:])
        self.assertRegex(log, r'idx=26 metres=29\d lanes=3', log[-3000:])


for _n in dir(_cc.RgKombi):  # only this file's own test runs here
    if _n.startswith('test_'):
        setattr(KakaoLanes, _n, None)
        setattr(NaverLanes, _n, None)


# 1.1.2: the distance bar test through rgkombi (the menu's kombi_bar_test file, read every second)
from test_cc_live import maneuver as _man, update as _upd  # noqa: E402


class RoadIsDistance(_cc.RgKombi):
    """1.1.3: a maneuver whose road name is only a distance ("14m", car 2026-12-16 21:50) is shown as a maneuver with no road"""
    def roads(self, reqs):
        return {self.text_at_bom(r['body'])[0] for r in reqs if r['method'] == 0x3 and r['body'][8] == 3 and r['body'][5:8] == b'\0\0\0'
                and len(r['body']) > 9}

    def test_distance_as_road_dropped(self):
        for name in ('14m', '14 m', '1.2 km', '300ft'):
            with self.subTest(name=name):
                self.k.take()
                self.start()
                self.msg(0x5202, _man(0, 1, name))
                self.msg(0x5201, _upd())
                reqs = self.wait_requests(97)
                self.assertTrue(reqs, self.logtext())
                self.assertNotIn(name, self.roads(reqs))
                self.stop()

    def test_real_names_kept(self):
        self.start()
        self.msg(0x5202, _man(0, 1, '14m로'))
        self.msg(0x5201, _upd())
        self.assertIn('14m로', self.roads(self.wait_requests(97)))


class NoSongWithoutRoute(_cc.RgKombi):
    """1.1.4: without a route a new song sends nothing to the KOMBI (1.1.0 - 1.1.3 showed it as an arrow-less maneuver)"""
    def song(self, title, artist):
        self.msg(0x5001, _cc.tlv(0, _cc.tlv(1, title.encode() + b'\0') + _cc.tlv(12, artist.encode() + b'\0')))

    def test_nothing_sent(self):
        (self.cfg / 'debug_log').write_text('1')
        (self.cfg / 'kombi_idle_unit').write_text('3')  # an old switch file left behind: read by nothing
        self.start()
        self.song('First', 'Artist')                      # the session's first song: not shown
        time.sleep(0.5)
        self.song('Bohemian Rhapsody (Remastered 2011)', 'Queen')
        time.sleep(2.5)
        reqs = [r for r in self.k.take() if r['method'] in (0x2, 0x3, 0x9, 0xA, 0xB, 0xC, 0xE, 0x10)]
        self.assertEqual(reqs, [], self.logtext())
        self.assertIn('CPA Refine: new song: Bohemian Rhapsody', self.logtext())
        self.assertNotIn('song without a route', self.logtext())
        self.assertNotIn('unit sweep', self.logtext())


class NoSystemLogLines(_cc.RgKombi):
    """1.2.0: 1.1.1's camera lines and 1.1.5's CarPlay voice lines from the system log are out, also with debug_log"""
    def slog_lines(self, *lines):
        with self.slog.open('a') as f:
            for l in lines:
                f.write('Dec 17 00:30:00    3 10000     0 %s\n' % l)

    def test_not_logged_with_debug_log(self):
        (self.cfg / 'debug_log').write_text('1')
        self.start()
        self.msg(0x5001, _cc.tlv(0, _cc.tlv(1, b'First\0')))  # the hook's first message starts its worker
        self.slog_lines('CCarPlayAudio::handleAltAudioUpdate bDuckAudio=0 mConnctionID=3 CountBuildHighSync=0 TurnByTurn=0',
                        'Navigation Owner : None', 'SomeIP: CSomeIPSignRecognitionFrontCameraClientBase:connect: clientid: 5')
        time.sleep(1.5)
        log = self.logtext()
        self.assertNotIn('system log (audio)', log)
        self.assertNotIn('system log (camera)', log)
