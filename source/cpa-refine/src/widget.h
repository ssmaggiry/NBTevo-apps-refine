// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// CPA Refine 1.3.2_Test - 1.3.4_Test: the safe-drive HUD widget (the song screen in the G30 windscreen HUD while no route runs).
//
//   CPM_WIDGET=1 LD_PRELOAD=libcpprobe.so /bin/cat      (boot.sh, once a boot, its keeper starts it again after an end; never returns)
//
// The HUD picture and its handover are NEXTHUD's (G30-ID6/NEXTHUD, G30-NEXTHUD v1.0 beta, src/nexthud.h run / openAll / closeAll /
// drain, PolyForm Noncommercial), which runs this way on G30s for long drives: the picture-in-picture of pip.h / pipscreen.h (NBT-AAD's
// car-verified G30 PiP, unchanged), the unit's own address (no vlan73 alias), the factory guidance instance 0xC8, a picture posted when
// it changes and every 5 s anyway, DisplaySink renewed every 10 s, the cluster's messages read away between our calls, refused opens
// tried again after 10 s / 30 s / 5 min and not after 6. During a route the HUD is the KOMBI's own (CPA Refine 1.2.0's arrows from
// librghook-kombi, NEXTHUD's "기존 경로 안내"): the widget closes, marks the release (kRelease) and drops its alive file, so the KOMBI
// worker draws at once; 2 s after the route it opens again (10 s until 1.3.3_Test). A BMW route: closed without our cancel (that route owns the guidance).
// Not taken from NEXTHUD: its drawings, themes, cars, cameras, places. 1.3.0 / 1.3.1_Test's own daemon (libcphg.so, ftojke cphud-hg,
// started by mm-ipod, a vlan73 alias by ifconfig) is gone: those reset the unit 14 - 20 s after the widget began (2026-12-17).
//
// The loop (every 250 ms):
//   - the switches every 2 s (in the settings folder; the menu writes them): hud_widget (on), hud_widget_song_off (1.3.4; bar_off before; 1.3.3_Test: the
//     time played and the staged test are out, the owner after the car, 2026-12-20)
//   - the state file librghook-kombi writes from mm-ipod (rgkombi.cpp cpwWrite): the route, the song, its cover's number
//   - open while: on, song info on, the state fresh (CarPlay connected), a song known, no CarPlay route (and 2 s after one), no BMW route
//   - while open: the song screen (widget_render.hpp) posted when it changes (at most every 400 ms) and every 5 s anyway: the bar
//     moves in 5 s steps; the alive file every pass; DisplaySink renewed every 10 s
//   - 1.3.3_Test (the car, 2026-12-20): a new song waits up to 1.5 s for its cover (one picture, not "no cover" then the cover);
//     a line a minute says how many pictures went
//   - 1.3.6_Test (the car, 2026-12-22): the cluster moves the picture to the instrument display while the HUD is off or a BMW warning
//     has it (newDisplaySink selection 1); our last picture then stood there, tiny, over the rev counter (1.3.3 - 1.3.5 only stopped
//     posting). Now parked: our guidance cancelled and the window gone, so the cluster shows its own dials; only the DisplaySink
//     subscription stays, to hear that the HUD is back (asked anew every 10 s, 20 s after a minute, in case it does not say so)
//   - 1.3.4_Test (the car, 2026-12-20): the switch hud_widget_song_off (menu "HUD에 곡 정보 표시", the cover, title, artist and bar at
//     once; hud_widget_bar_off is not read any more; 1.4.1_Test: this one neither): off, the widget has nothing to show and lets the HUD go; the song's first
//     picture (cover=) is shown at once, its second (cover2=, rghook.c) only if the first does not decode, the note if neither does;
//     a new song waits up to 3 s for its picture; the HUD comes back 2 s after a route (10 s before; rgkombi.cpp's gap is 5 s now)
//   - 1.4.0_Test (the owner, 2026-12-21): the RPM screen instead of the song (in M; since 1.4.1_Test in the drive mode Sport)
//     (widget_gauge.hpp: shift light, the factory sport HUD's RPM bar, the RPM and the gear), also without a song.
//     hud_shift_rpm "<first light> <all blinking> <red zone>" (menu page 741) moves the lights and zones (3250 5525 6500).
//   - 1.4.1_Test (the owner, 2026-12-22): the menu's everyday screen: the song, or the RPM screen always (hud_widget_rpm); with the song,
//     the RPM screen in Sport, Sport+ and Sport Individual (D, S and M) unless hud_sport_rpm_off (menu "스포츠 모드 시 인디케이터"; without hud_widget too, 1.4.5_Test). RPM, gear and drive
//     mode are the plugin's CDS record (cpm.cpp cdsWrite, G30-NEXTHUD's way): 1.4.0_Test's worker of its own (libcpgauge.so, MOST
//     watch for M) died twice in the car before two resets and is gone. The bar glides (easeBar); a picture goes when it changed, every
//     40 / 60 / 80 / 160 ms by how long drawing and posting take (NEXTHUD's fastGap), never faster than hud_gauge_fps (25)
//   - 1.4.3_Test (the owner, 2026-12-23): in Sport (hud_route_sport_off not there; hud_sport_rpm_off until 1.4.4_Test) the RPM screen stays on, and opens, over a CarPlay
//     route; in the other modes the route has the HUD, whatever the everyday screen. A BMW route closes the widget, always.
// Guard (the owner: one reset is enough): widget_live goes on the flash (synced) before every open and away 60 s after it (or at a
// clean close). Still there when this loop starts = the last boot ended while the widget held the HUD: the switch hud_widget is taken
// away (the menu shows it off), widget_failed is written, and the widget stays off until the owner turns it on again. boot.sh's own
// bootloop guard (2 failed boots: safe mode, no widget) is the second net.
// Logs: /dev/shmem/carplaymenu-widget.log (RAM), and every line on the flash too (<settings>/logs/cpa-widget.log, the last boot's .1;
// synced while the guard watches), so a reset leaves its last lines. No floating point; divisions by aeabi_div.c; every buffer handed
// to the system 8-aligned (NEXTHUD AGENTS.md: the 8-byte rule).
#pragma once
#include "pip.h"
#include "pipscreen.h"
#include "widget_render.hpp"
#include "widget_gauge.hpp"

#ifndef KOMBI_HOST
extern "C" {
int fsync(int);
int rename(const char *, const char *);
int spawn(const char *, int, const int *, const void *, char *const *, char *const *);
}
#else
int cpwHostSpawn(const char *path, char *const *argv, char *const *envp);  // tests/widget_loop_host.cpp
#endif
extern "C" int cpw_cover_load(const char *path, unsigned char *out);  // widget_cover.c (stb_image)
extern "C" int cpw_png_load(const char *path, unsigned char *out, int w, int h);  // 1.4.0_Test: the RPM screen's pictures

namespace cpwl {
using namespace pip;

// ---- small things -----------------------------------------------------------------------------------------------------------------
alignas(8) const char kRamLog[] = "/dev/shmem/carplaymenu-widget.log";
alignas(8) const char kState[] = "/dev/shmem/carplaymenu-widget.state";
alignas(8) const char kAlive[] = "/dev/shmem/carplaymenu-widget.alive";
alignas(8) const char kRelease[] = "/dev/shmem/carplaymenu-widget.release";
alignas(8) const char kCover[] = "/dev/shmem/carplaymenu-cover.img";
alignas(8) const char kCover2[] = "/dev/shmem/carplaymenu-cover2.img";  // 1.3.4_Test: the song's second picture
alignas(8) const char kGaugeCds[] = "/dev/shmem/carplaymenu-cds.state";       // 1.4.1_Test: the plugin's RPM, gear and drive mode
alignas(8) const char kGaugeWant[] = "/dev/shmem/carplaymenu-gauge.want";    // 1.4.0_Test: ours: the RPM screen could be shown
alignas(8) const char *const kCfgDirs[2] = { "/var/opt/hmi/data/rw/carplaymenu", "/fs/sda1/opt/hmi/data/ID5/carplaymenu" };
alignas(8) char g_cfg[96];        // the settings folder found at start
alignas(8) char g_flashLog[128];  // <settings>/logs/cpa-widget.log
alignas(8) u32 g_ramBytes, g_flashLines;
alignas(8) bool g_syncLog;        // while the guard watches: every flash line synced

struct alignas(8) Ts {
  long sec, nsec;
};
alignas(8) int (*g_clock)(int, Ts *);
bool clockInit() {
  if (!g_clock)
    g_clock = (int (*)(int, Ts *))dlsym(dlopen("libc.so.3", 2), "clock_gettime");
  return g_clock != 0;
}
int logStamp(char *b) {
  if (!g_clock)
    return 0;
  alignas(8) Ts t;
  if (g_clock(0, &t) != 0)  // CLOCK_REALTIME, shown in KST
    return 0;
  u32 ms = (u32)((unsigned long)t.nsec / 1000000u);
  if ((unsigned long)t.sec < 1577836800ul) {  // 1.3.3_Test: the clock not set yet (early at boot it reads 1970): time since boot
    alignas(8) Ts m;
    if (g_clock(2, &m) != 0)
      return 0;
    return snprintf(b, 24, "boot+%u.%03us ", (u32)m.sec, (u32)((unsigned long)m.nsec / 1000000u));
  }
  u32 d = (u32)((unsigned long)(t.sec + 9 * 3600) % 86400u);
  return snprintf(b, 24, "%02u:%02u:%02u.%03u ", d / 3600u, d / 60u % 60u, d % 60u, ms);
}
u32 nowMs() {  // CLOCK_MONOTONIC, as rgkombi.cpp's nowMs: the alive file and the state file compare across the two processes
  alignas(8) static Ts t;
  if (!g_clock || g_clock(2, &t))
    return 0;
  return (u32)t.sec * 1000u + (u32)t.nsec / 1000000u;
}
void sleepMs(u32 ms) {
  usleep(ms * 1000);
}
u32 slen(const char *s) {
  u32 n = 0;
  while (s[n])
    n++;
  return n;
}
void logLine(const char *s) {
  u32 n = slen(s);
  alignas(8) char ts[24];
  int tn = logStamp(ts);
  int flags = g_ramBytes > 1024 * 1024 ? 0x301 /* O_WRONLY | O_CREAT | O_TRUNC */ : 0x109 /* O_WRONLY | O_CREAT | O_APPEND */;
  if (flags == 0x301)
    g_ramBytes = 0;
  int fd = open(kRamLog, flags, 0666);
  if (fd >= 0) {
    if (tn > 0)
      write(fd, ts, (unsigned long)tn);
    write(fd, s, n);
    write(fd, "\n", 1);
    close(fd);
    g_ramBytes += n + 1 + (u32)(tn > 0 ? tn : 0);
  }
  if (g_flashLog[0] && g_flashLines < 20000) {  // the flash copy: a reset leaves the last lines
    fd = open(g_flashLog, 0x109, 0666);
    if (fd >= 0) {
      if (tn > 0)
        write(fd, ts, (unsigned long)tn);
      write(fd, s, n);
      write(fd, "\n", 1);
      if (g_syncLog)
        fsync(fd);
      close(fd);
      g_flashLines++;
    }
  }
}
int readFile(const char *path, char *buf, u32 cap) {
  int fd = open(path, 0);
  if (fd < 0)
    return -1;
  u32 n = 0;
  while (n + 1 < cap) {
    long r = read(fd, buf + n, cap - 1 - n);
    if (r <= 0)
      break;
    n += (u32)r;
  }
  close(fd);
  buf[n] = 0;
  return (int)n;
}
void writeFile(const char *path, const char *text, bool synced) {
  int fd = open(path, 0x301, 0666);
  if (fd < 0)
    return;
  write(fd, text, slen(text));
  if (synced)
    fsync(fd);
  close(fd);
}
void cfgPath(char *p, u32 cap, const char *name) {
  snprintf(p, cap, "%s/%s", g_cfg, name);
}
bool cfgHas(const char *name) {
  alignas(8) char p[160], b[4];
  cfgPath(p, sizeof p, name);
  return readFile(p, b, sizeof b) >= 0;
}
u32 cfgNum(const char *name, u32 def, u32 max) {
  alignas(8) char p[160], b[16];
  cfgPath(p, sizeof p, name);
  int n = readFile(p, b, sizeof b);
  if (n > 0 && b[0] >= '0' && b[0] <= '9') {
    u32 v = 0;
    for (int k = 0; k < n && b[k] >= '0' && b[k] <= '9'; k++)
      v = v * 10 + (u32)(b[k] - '0');
    return v <= max ? v : def;
  }
  return def;
}

// ---- the menu's USB rows (cpm.cpp usb::thread, rghook.c usb_watch_step) --------------------------------------------------------------
// The menu writes "USB1 <ms> copy|update|reboot|back". mm-ipod looks every 300 ms and comes first; a request 1.2 s old is still there only
// without CarPlay: taken here (the unlink decides who has it), under 10 s old. usb.sh gets this process's environment without
// LD_PRELOAD and CPM_* (with them its shell would run this loop) and only the three standard files, none of our connections.
alignas(8) const char kUsbReq[] = "/dev/shmem/carplaymenu-usbreq";
alignas(8) char g_usbSh[160];
int usbAct(const char *b, u32 now) {  // 0 copy, 1 update, 2 reboot, 3 back (1.4.7_Test); -1 not ours (yet)
  static const char kHead[] = "USB1 ";
  static const char *const kNames[4] = { "copy", "update", "reboot", "back" };
  u32 i = 0, t = 0, digits = 0;
  for (; kHead[i]; i++)
    if (b[i] != kHead[i])
      return -1;
  for (; b[i] >= '0' && b[i] <= '9' && digits < 10; i++, digits++)
    t = t * 10 + (u32)(b[i] - '0');
  if (!digits || b[i++] != ' ')
    return -1;
  u32 d = now - t;
  if (d < 1200 || d >= 10000)
    return -1;
  for (int k = 0; k < 4; k++) {
    u32 n = 0;
    while (kNames[k][n] && b[i + n] == kNames[k][n])
      n++;
    if (!kNames[k][n] && (b[i + n] == 0 || b[i + n] == '\n'))
      return k;
  }
  return -1;
}
void usbService(u32 now) {
  alignas(8) static u32 tLook;
  if (now - tLook < 250)
    return;
  tLook = now;
  alignas(8) char b[48];
  if (readFile(kUsbReq, b, sizeof b) <= 0)
    return;
  int k = usbAct(b, now);
  if (k < 0 || unlink(kUsbReq) != 0)
    return;
  alignas(8) static char aCopy[] = "copy";
  alignas(8) static char aUpdate[] = "update";
  alignas(8) static char aReboot[] = "reboot";
  alignas(8) static char aBack[] = "back";
  alignas(8) static char a0[] = "ksh";
  alignas(8) static char aWho[] = "widget";
  alignas(8) static const char kKsh[] = "/bin/ksh";
  alignas(8) static char *argv[5];
  alignas(8) static char *envp[64];
  static const char *const kDirs[2] = { "/var/opt/hmi/data/rw/Plugins/CarPlayMenu/usb.sh", "/fs/sda1/opt/hmi/data/ID5/Plugins/CarPlayMenu/usb.sh" };
  alignas(8) char c[8];
  snprintf(g_usbSh, sizeof g_usbSh, "%s", readFile(kDirs[0], c, sizeof c) > 0 ? kDirs[0] : kDirs[1]);
  argv[0] = a0;
  argv[1] = g_usbSh;
  argv[2] = k == 0 ? aCopy : k == 1 ? aUpdate : k == 2 ? aReboot : aBack;
  argv[3] = aWho;
  argv[4] = 0;
  char ***ev = (char ***)dlsym(dlopen("libc.so.3", 2), "environ");
  u32 n = 0;
  for (char **e = ev ? *ev : 0; e && *e && n + 1 < 64; e++) {
    static const char *const kDrop[2] = { "LD_PRELOAD=", "CPM_" };
    bool drop = false;
    for (int j = 0; j < 2; j++) {
      const char *p = kDrop[j], *q = *e;
      while (*p && *p == *q)
        p++, q++;
      drop = drop || !*p;
    }
    if (!drop)
      envp[n++] = *e;
  }
  envp[n] = 0;
#ifdef KOMBI_HOST
  int pid = cpwHostSpawn(kKsh, argv, envp);
#else
  alignas(8) static int map[3] = { 0, 1, 2 };
  alignas(8) static unsigned long long inherit[64];  // struct inheritance, all zero: defaults (routewatch.h)
  int pid = spawn(kKsh, 3, map, inherit, argv, envp);
#endif
  alignas(8) char m[100];
  snprintf(m, sizeof m, "widget: usb: asked by the menu, no CarPlay: usb.sh %s started (pid %d)", argv[2], pid);
  logLine(m);
}

// ---- the state file (rgkombi.cpp cpwWrite) ---------------------------------------------------------------------------------------
struct State {
  u32 t, status, dur, pos, posKnown, gen;
  int have, bmw, known, cover, cover2;
  char title[128], artist[128];
};
bool startsWith(const char *s, const char *p) {
  while (*p)
    if (*s++ != *p++)
      return false;
  return true;
}
int toInt(const char *s) {
  int sign = 1, v = 0;
  if (*s == '-') {
    sign = -1;
    s++;
  }
  while (*s >= '0' && *s <= '9')
    v = v * 10 + (*s++ - '0');
  return sign * v;
}
void copyLine(char *dst, u32 cap, const char *s) {
  u32 i = 0;
  while (s[i] && s[i] != '\n' && i + 1 < cap) {
    dst[i] = s[i];
    i++;
  }
  dst[i] = 0;
}
bool readState(State &st) {
  alignas(8) static char b[1024];
  int n = readFile(kState, b, sizeof b);
  if (n <= 0)
    return false;
  bool end = false;
  for (const char *l = b; *l;) {
    if (startsWith(l, "end"))
      end = true;
    while (*l && *l != '\n')
      l++;
    if (*l)
      l++;
  }
  if (!end)
    return false;  // a file caught half written: the last whole one is kept
  memset(&st, 0, sizeof st);
  st.cover = -1;
  st.cover2 = -1;
  for (const char *l = b; *l;) {
    const char *eq = l;
    while (*eq && *eq != '=' && *eq != '\n')
      eq++;
    if (*eq == '=') {
      const char *v = eq + 1;
      u32 k = (u32)(eq - l);
#define CPW_KEY(name) (k == sizeof(name) - 1 && startsWith(l, name))
      if (CPW_KEY("t"))
        st.t = (u32)toInt(v);
      else if (CPW_KEY("have"))
        st.have = toInt(v);
      else if (CPW_KEY("bmw"))
        st.bmw = toInt(v);
      else if (CPW_KEY("known"))
        st.known = toInt(v);
      else if (CPW_KEY("status"))
        st.status = (u32)toInt(v);
      else if (CPW_KEY("dur"))
        st.dur = (u32)toInt(v);
      else if (CPW_KEY("pos"))
        st.pos = (u32)toInt(v);
      else if (CPW_KEY("pos_known"))
        st.posKnown = (u32)toInt(v);
      else if (CPW_KEY("cover"))
        st.cover = toInt(v);
      else if (CPW_KEY("cover2"))
        st.cover2 = toInt(v);
      else if (CPW_KEY("gen"))
        st.gen = (u32)toInt(v);
      else if (CPW_KEY("title"))
        copyLine(st.title, sizeof st.title, v);
      else if (CPW_KEY("artist"))
        copyLine(st.artist, sizeof st.artist, v);
#undef CPW_KEY
    }
    while (*l && *l != '\n')
      l++;
    if (*l)
      l++;
  }
  return true;
}

// ---- the RPM, the gear and the drive mode: the plugin's CDS record (cpm.cpp cdsWrite) -----------------------------------------------
struct Gauge {
  u32 t;                // when the RPM last came
  int rpm, gear, mode;  // gear 5..12 = 1..8, 3 P, 2 R, 1 N; mode (driving.mode35up): 1 .. 3 the Sport modes, 4 Comfort (cpm.cpp); -1 not known
};
// ms since another process wrote its time t. It may be a little later than our `now` (taken before the file was read): then 0, not
// 4 billion, which until 1.4.0_Test could close the HUD for a moment (tests/test_widget_loop.py, 2026-12-22)
u32 age(u32 now, u32 t) {
  u32 d = now - t;
  return d & 0x80000000u ? 0 : d;
}
bool readGauge(Gauge &g) {
  alignas(8) static char b[160];
  int n = readFile(kGaugeCds, b, sizeof b);
  if (n <= 0)
    return false;
  bool end = false;
  for (const char *l = b; *l;) {
    if (startsWith(l, "end"))
      end = true;
    while (*l && *l != '\n')
      l++;
    if (*l)
      l++;
  }
  if (!end)
    return false;
  memset(&g, 0, sizeof g);
  g.rpm = g.mode = -1;
  for (const char *l = b; *l;) {
    const char *eq = l;
    while (*eq && *eq != '=' && *eq != '\n')
      eq++;
    if (*eq == '=') {
      const char *v = eq + 1;
      u32 k = (u32)(eq - l);
#define CPG_KEY(name) (k == sizeof(name) - 1 && startsWith(l, name))
      if (CPG_KEY("t"))
        g.t = (u32)toInt(v);
      else if (CPG_KEY("rpm"))
        g.rpm = toInt(v);
      else if (CPG_KEY("gear"))
        g.gear = toInt(v);
      else if (CPG_KEY("mode"))
        g.mode = toInt(v);
#undef CPG_KEY
    }
    while (*l && *l != '\n')
      l++;
    if (*l)
      l++;
  }
  return true;
}
// hud_shift_rpm "<first light> <all blinking> <red zone>" (the menu's page 741 writes it from the red zone 4500 .. 7000: blink and
// yellow at 85 %, first light at half of it (1.4.4_Test, the owner; 9/10 and 9/14 until 1.4.3_Test: such a file is read as the new
// level)):
// 1000..9000, rising; else 3250 5525 6500 (red zone 6500: the owner's default, 2026-12-22)
// 1.4.0_Test: the RPM screen's fixed gauge from the plugin folder (plugin/gauge_bar.png, 277 x 160), or the built-in one
// (gauge_assets.h); the moving bar is drawn (1.4.1_Test). Read each time the RPM screen opens, so a picture changed by an update is used at the next M.
alignas(8) uint8_t g_gBar[277 * 160 * 4];
bool g_gPics;
alignas(8) const char kPlugA[] = "/var/opt/hmi/data/rw/Plugins/CarPlayMenu/";
alignas(8) const char kPlugB[] = "/fs/sda1/opt/hmi/data/ID5/Plugins/CarPlayMenu/";
void loadGaugePics() {
  const char *dirs[2] = { kPlugA, kPlugB };
  g_gPics = false;
  for (int i = 0; i < 2 && !g_gPics; i++) {
    alignas(8) char a[160];
    snprintf(a, sizeof a, "%sgauge_bar.png", dirs[i]);
    g_gPics = cpw_png_load(a, g_gBar, 277, 160) != 0;
  }
  logLine(g_gPics ? "widget: RPM screen: the gauge from gauge_bar.png"
                  : "widget: RPM screen: the built-in gauge (no gauge_bar.png of 277 x 160)");
}

void readShift(u32 *s) {
  s[0] = 3250;
  s[1] = 5525;  // 1.4.1_Test (the owner, 2026-12-22): red zone 6500; as the menu's level writes it
  s[2] = 6500;
  alignas(8) char p[160], b[32];
  cfgPath(p, sizeof p, "hud_shift_rpm");
  if (readFile(p, b, sizeof b) <= 0)
    return;
  const char *q = b;
  int a = toInt(q);
  while (*q >= '0' && *q <= '9')
    q++;
  while (*q == ' ' || *q == '\t')
    q++;
  int c = toInt(q);
  if (a >= 1000 && a <= 9000 && c > a && c <= 9000) {
    s[0] = (u32)a;
    s[1] = (u32)c;
    s[2] = (u32)c + 500;  // a file of two numbers (before the red zone level)
  }
  while (*q >= '0' && *q <= '9')
    q++;
  while (*q == ' ' || *q == '\t')
    q++;
  int r = toInt(q);
  if (r > (int)s[1] && r <= 9000) {
    s[2] = (u32)r;
    if (s[0] == (s[2] * 9u / 14u + 25u) / 50u * 50u || s[0] == s[2] / 2u) {  // the menu's: until 1.4.3_Test, and since
      s[0] = s[2] / 2u;
      if (s[1] == s[2] / 10u * 9u)  // blinking from 90 % in the first 1.4.4_Test and before
        s[1] = s[2] / 20u * 17u;
    }
  }
}

// 1.4.4_Test: each upshift in the log, 3 s before to 2 s after it, a value every 0.1 s as the car gives them: "ms rpm/shown gear", b =
// blinking; ms from the upshift. Kept in memory, written 2 s after the shift, 60 a boot at most.
struct ShiftLog {
  struct Px {
    u32 t;
    int rpm, shown;
    u8 gear, blink;
  } px[64];
  u32 n, tUp, count;
  int from, to;
  bool due;
};
alignas(8) ShiftLog g_shiftLog;
void shiftAdd(u32 t, int rpm, int shown, int gear, bool blink) {
  ShiftLog::Px &p = g_shiftLog.px[g_shiftLog.n++ & 63u];
  p.t = t;
  p.rpm = rpm;
  p.shown = shown;
  p.gear = (u8)gear;
  p.blink = blink;
}
void shiftUp(u32 now, int from, int to) {
  if (g_shiftLog.due || g_shiftLog.count >= 60)
    return;
  g_shiftLog.due = true;
  g_shiftLog.count++;
  g_shiftLog.tUp = now;
  g_shiftLog.from = from;
  g_shiftLog.to = to;
}
void shiftWrite(u32 now) {
  ShiftLog &g = g_shiftLog;
  if (!g.due || now - g.tUp < 2000)
    return;
  g.due = false;
  alignas(8) char b[220];
  int k = 0, on = 0;
  for (u32 i = g.n > 64 ? g.n - 64 : 0; i < g.n; i++) {
    const ShiftLog::Px &p = g.px[i & 63u];
    int ms = (int)(p.t - g.tUp);
    if (ms < -3000 || ms > 2000)
      continue;
    if (!on)
      k = snprintf(b, sizeof b, "widget: shift %d>%d:", g.from, g.to);
    k += snprintf(b + k, sizeof b - (u32)k, " %d %d/%d %d%s", ms, p.rpm, p.shown, (int)p.gear, p.blink ? "b" : "");
    if (++on == 8) {
      logLine(b);
      on = 0;
    }
  }
  if (on)
    logLine(b);
}

// ---- the session (NEXTHUD nexthud.h, unchanged in what it sends) -----------------------------------------------------------------
struct ScreenApi {
  int (*screen_create_context)(void **, int);
  int (*screen_destroy_context)(void *);
  int (*screen_get_context_property_iv)(void *, int, int *);
  int (*screen_get_context_property_pv)(void *, int, void **);
  int (*screen_get_display_property_iv)(void *, int, int *);
  int (*screen_create_window)(void **, void *);
  int (*screen_destroy_window)(void *);
  int (*screen_create_window_buffers)(void *, int);
  int (*screen_set_window_property_iv)(void *, int, const int *);
  int (*screen_set_window_property_pv)(void *, int, void **);
  int (*screen_set_window_property_cv)(void *, int, int, const char *);
  int (*screen_get_window_property_iv)(void *, int, int *);
  int (*screen_get_window_property_pv)(void *, int, void **);
  int (*screen_get_buffer_property_iv)(void *, int, int *);
  int (*screen_get_buffer_property_pv)(void *, int, void **);
  int (*screen_post_window)(void *, void *, int, const int *, int);
  int (*screen_flush_context)(void *, int);
  bool load() {
    void *h = dlopen("libscreen.so.1", 2);
    if (!h)
      h = dlopen("libscreen.so", 2);
    if (!h) {
      logLine("widget: no libscreen.so.1");
      return false;
    }
    struct Sym {
      const char *name;
      void **to;
    };
    const Sym syms[] = {
      { "screen_create_context", (void **)&screen_create_context },
      { "screen_destroy_context", (void **)&screen_destroy_context },
      { "screen_get_context_property_iv", (void **)&screen_get_context_property_iv },
      { "screen_get_context_property_pv", (void **)&screen_get_context_property_pv },
      { "screen_get_display_property_iv", (void **)&screen_get_display_property_iv },
      { "screen_create_window", (void **)&screen_create_window },
      { "screen_destroy_window", (void **)&screen_destroy_window },
      { "screen_create_window_buffers", (void **)&screen_create_window_buffers },
      { "screen_set_window_property_iv", (void **)&screen_set_window_property_iv },
      { "screen_set_window_property_pv", (void **)&screen_set_window_property_pv },
      { "screen_set_window_property_cv", (void **)&screen_set_window_property_cv },
      { "screen_get_window_property_iv", (void **)&screen_get_window_property_iv },
      { "screen_get_window_property_pv", (void **)&screen_get_window_property_pv },
      { "screen_get_buffer_property_iv", (void **)&screen_get_buffer_property_iv },
      { "screen_get_buffer_property_pv", (void **)&screen_get_buffer_property_pv },
      { "screen_post_window", (void **)&screen_post_window },
      { "screen_flush_context", (void **)&screen_flush_context },
    };
    for (unsigned i = 0; i < sizeof syms / sizeof syms[0]; i++) {
      *syms[i].to = dlsym(h, syms[i].name);
      if (!*syms[i].to) {
        alignas(8) char b[96];
        snprintf(b, sizeof b, "widget: libscreen has no %s", syms[i].name);
        logLine(b);
        return false;
      }
    }
    return true;
  }
};

alignas(8) ScreenApi g_api;
alignas(8) ScreenOutput<ScreenApi> g_out;
alignas(8) Session g_ss;
alignas(8) bool g_apiOk;
alignas(8) u8 g_hud[kHudW * kHudH * 4];
alignas(8) u8 g_cover[cpw::kCover * cpw::kCover * 3];
alignas(8) bool g_coverOk;

void releaseMark(bool on) {
  if (!on) {
    unlink(kRelease);
    return;
  }
  int fd = open(kRelease, 0x101, 0666);  // O_WRONLY | O_CREAT
  if (fd < 0)
    return;
  write(fd, "1\n", 2);
  close(fd);
}
// always 12 bytes, written over the old ones (no truncation first): the KOMBI worker never reads an empty file
void alive(u32 now) {
  alignas(8) char b[16];
  snprintf(b, sizeof b, "%-11u\n", now ? now : 1);
  int fd = open(kAlive, 0x101, 0666);
  if (fd < 0)
    return;
  write(fd, b, 12);
  close(fd);
}
// the captured route start again on the guidance instance: our picture back after the CarPlay arrows drew meanwhile
bool replayRoute() {
  alignas(8) static u8 b[512];
  for (u32 i = 0; i < T::phase_b_count; i++) {
    u32 n = 0;
    u16 m;
    alive(nowMs());  // each call may wait up to 2 s for the cluster
    if (!graphFrame(i, g_ss.handle, b, n, m) || !g_ss.call(m, b, n))
      return false;
  }
  return true;
}
void closeAll(bool cancel) {
  if (cancel)
    g_ss.stop();
  else {  // a BMW route owns the guidance now: no cancel of ours, only our ends closed
    if (g_ss.gFd >= 0)
      close(g_ss.gFd);
    if (g_ss.udpFd >= 0 && g_ss.localPort)
      g_ss.sd(0);
    if (g_ss.udpFd >= 0)
      close(g_ss.udpFd);
    if (g_ss.sinkFd >= 0)
      close(g_ss.sinkFd);
    g_ss.gFd = g_ss.udpFd = g_ss.sinkFd = -1;
  }
  g_out.close();
  unlink(kAlive);
}
bool openAll(u32 now) {
  releaseMark(false);
  alive(now);  // the KOMBI worker steps aside first (its tick is 500 ms at most)
  sleepMs(700);
  if (!g_apiOk)
    g_apiOk = g_api.load();
  if (!g_apiOk)
    return false;
  g_out.init(&g_api, sleepMs);
  if (!g_out.inspect()) {
    logLine("widget: Screen refused");
    g_out.close();
    unlink(kAlive);
    return false;
  }
  Config c;
  c.g30();  // the unit's own address, the factory guidance instance (pip.h Config: both NEXTHUD's defaults)
  g_ss.init(c);
  alive(nowMs());
  if (!g_ss.connectSink()) {
    logLine("widget: no DisplaySink from the cluster");
    closeAll(false);
    return false;
  }
  alignas(8) char b[96];
  snprintf(b, sizeof b, "widget: newDisplaySink: %s (selection %u)", g_ss.sink == kHudSink ? "HUD 277x160" : "instrument display 620x313",
           g_ss.sel);
  logLine(b);
  if (g_ss.sink != kHudSink) {  // 1.3.6_Test: the HUD is off: wait for it, nothing shown (not a failed open any more)
    g_out.close();
    return true;
  }
  g_out.profile = kMetaHudMap;
  alive(nowMs());
  if (!g_ss.startGuidance() || !g_out.create()) {
    logLine("widget: guidance or the window refused");
    closeAll(true);
    return false;
  }
  return true;
}
// 1.3.6_Test: the picture off the cluster (the guidance cancelled, the window gone), the DisplaySink connection kept
void park() {
  if (g_ss.gFd >= 0 && g_ss.handle && !g_ss.broken) {  // the first half of Session::stop
    alignas(8) static u8 b[512];
    for (u32 i = 0; i < T::cancel_count; i++) {
      const T::Frame &f = T::cancel[i];
      if (f.len > sizeof b || f.len < 4)
        break;
      memcpy(b, f.body, f.len);
      put32(b, g_ss.handle);
      if (!g_ss.call(f.method, b, (u32)f.len))
        break;
    }
  }
  if (g_ss.gFd >= 0)
    close(g_ss.gFd);
  g_ss.gFd = -1;
  g_ss.handle = 0;
  g_ss.broken = false;  // of the guidance connection, closed now
  g_out.close();
}
// the HUD is back: the window and the guidance again on the DisplaySink connection kept
bool unpark() {
  g_out.init(&g_api, sleepMs);
  if (!g_out.inspect())
    return false;
  g_out.profile = kMetaHudMap;
  return g_ss.startGuidance() && g_out.create();
}
// while parked: a new DisplaySink connection, whose first message names the sink of now
bool askSink() {
  if (g_ss.udpFd >= 0 && g_ss.localPort)
    g_ss.sd(0);
  if (g_ss.udpFd >= 0)
    close(g_ss.udpFd);
  if (g_ss.sinkFd >= 0)
    close(g_ss.sinkFd);
  Config c = g_ss.c;
  Sock s = g_ss.s;
  g_ss.init(c);
  g_ss.s = s;
  return g_ss.connectSink();
}
// what the cluster sends between our calls, read away whole (NEXTHUD G30-3.10); newDisplaySink answered. false = the connection is gone
bool drain(int fd, bool sink) {
  for (int rounds = 0; rounds < 16; rounds++) {
    alignas(8) u8 h[16];
    long r = g_ss.s.recv_(fd, h, 16, kMsgPeek | kMsgDontwait);
    if (r == 0)
      return false;
    if (r < 16)
      return true;
    u32 len = get32(h + 4);
    if (len < 8 || len > 1000000)
      return false;
    u32 total = len + 8, first = total < 2048 ? total : 2048;
    alignas(8) static u8 m[2048], junk[512];
    if (!g_ss.recvAll(fd, m, first))
      return false;
    for (u32 left = total - first; left;) {
      u32 k = left > sizeof junk ? (u32)sizeof junk : left;
      if (!g_ss.recvAll(fd, junk, k))
        return false;
      left -= k;
    }
    if (!sink || g_ss.cookie(m, total))
      continue;
    u32 se = 0;
    Sink k2 = total <= 2048 ? parseSink(m, total, 0, 0, &se) : kNoSink;
    if (k2 == kNoSink)
      continue;
    if (k2 != g_ss.sink || se != g_ss.sel) {
      alignas(8) char b[96];
      snprintf(b, sizeof b, "widget: newDisplaySink again: %s (selection %u)", k2 == kHudSink ? "HUD" : "instrument display", se);
      logLine(b);
    }
    g_ss.sink = k2;
    g_ss.sel = se;
    alignas(8) u8 p[18];
    completion(p, se);
    if (!g_ss.sendAll(fd, p, 18))
      return false;
  }
  return true;
}
// 1.3.4_Test: at most 60 bytes of a title for the log, never cut inside a UTF-8 character (1.3.3_Test's 60-byte cut left half a
// Hangul syllable, and the log was not valid UTF-8)
void logTitle(char *d, u32 cap, const char *s) {
  u32 i = 0;
  while (s[i] && i < 60 && i + 1 < cap)
    i++;
  while (i > 0 && ((unsigned char)s[i] & 0xc0) == 0x80)
    i--;
  for (u32 k = 0; k < i; k++)
    d[k] = s[k];
  d[i] = 0;
}
void closeWhy(const char *why, const State &st) {
  alignas(8) char b[240], t[64];
  logTitle(t, sizeof t, st.title);
  snprintf(b, sizeof b, "widget: closed: %s (route %d, BMW route %d, song \"%s\")", why, st.have, st.bmw, t);
  logLine(b);
}

// ---- the guard ----------------------------------------------------------------------------------------------------------------------
void liveMark(bool on) {
  alignas(8) char p[160];
  cfgPath(p, sizeof p, "widget_live");
  if (on)
    writeFile(p, "1\n", true);
  else
    unlink(p);
  g_syncLog = on;
}
// the last boot ended while the widget held the HUD: off until the owner turns it on again
bool guardAtStart() {
  if (!cfgHas("widget_live"))
    return true;
  alignas(8) char p[160];
  cfgPath(p, sizeof p, "hud_widget");
  unlink(p);
  cfgPath(p, sizeof p, "hud_sport_rpm_off");  // 1.4.5_Test: the Sport rows open the HUD without hud_widget too
  writeFile(p, "1\n", true);
  cfgPath(p, sizeof p, "hud_route_sport_off");
  writeFile(p, "1\n", true);
  cfgPath(p, sizeof p, "widget_failed");
  writeFile(p, "the last boot ended while the widget held the HUD\n", true);
  liveMark(false);
  logLine("widget: GUARD: the last boot ended while the widget held the HUD: the widget is OFF (turn it on in the menu to try again)");
  return false;
}

// ---- the picture --------------------------------------------------------------------------------------------------------------------
struct Shown {
  u32 statusPlaying, coverSeq, bar;
  char title[128], artist[128];
};
bool sameText(const char *a, const char *b) {  // no libc string calls in this file
  while (*a && *a == *b)
    a++, b++;
  return *a == *b;
}
bool sameShown(const Shown &a, const Shown &b) {
  if (a.statusPlaying != b.statusPlaying || a.coverSeq != b.coverSeq || a.bar != b.bar)
    return false;
  for (u32 i = 0; i < sizeof a.title; i++) {
    if (a.title[i] != b.title[i])
      return false;
    if (!a.title[i])
      break;
  }
  for (u32 i = 0; i < sizeof a.artist; i++) {
    if (a.artist[i] != b.artist[i])
      return false;
    if (!a.artist[i])
      break;
  }
  return true;
}
void compose(const State &st, bool bar) {
  alignas(8) static cpw::WidgetView v;
  v.init();
  copyLine(v.title, sizeof v.title, st.title);
  copyLine(v.artist, sizeof v.artist, st.artist);
  v.dur_ms = st.dur;  // 0: length unknown, no bar and no time
  v.pos_ms = st.posKnown ? st.pos : 0;
  v.playing = st.status != 2 && st.status != 0;
  v.show_cover = true;
  v.show_artist = true;
  v.show_bar = bar;
  v.show_time = false;  // 1.3.3_Test: the time played is out
  v.cover = g_coverOk ? g_cover : 0;
  cpw::compose(g_hud, kHudW, kHudH, kHudW * 4, v);
}

// ---- the loop -----------------------------------------------------------------------------------------------------------------------
void run(bool usbOnly = false) {
  g_log = logLine;
  if (!clockInit())
    return;
  if (usbOnly) {  // 1.4.3_Test: safe mode: the menu's USB rows alone, so an install can leave it without CarPlay
    logLine("widget: safe mode: only the menu's USB rows (CPA Refine " CPA_VERSION ")");
    for (;;) {
      sleepMs(250);
      usbService(nowMs());
    }
  }
  // the settings folder (the HMI's rw link is there once the launcher ran; at boot the disk's own path)
  alignas(8) char probe[160];
  for (int i = 0; i < 2 && !g_cfg[0]; i++) {
    snprintf(probe, sizeof probe, "%s/.", kCfgDirs[i]);
    int fd = open(kCfgDirs[i], 0);
    if (fd >= 0) {
      close(fd);
      snprintf(g_cfg, sizeof g_cfg, "%s", kCfgDirs[i]);
    }
  }
  if (!g_cfg[0])
    snprintf(g_cfg, sizeof g_cfg, "%s", kCfgDirs[0]);
  {  // the flash log: this boot's, the last one kept as .1 (only at the first start of a boot: the keeper's restarts append)
    alignas(8) char p1[160];
    snprintf(g_flashLog, sizeof g_flashLog, "%s/logs/cpa-widget.log", g_cfg);
    snprintf(p1, sizeof p1, "%s.1", g_flashLog);
    alignas(8) char mark[8];
    if (readFile("/dev/shmem/carplaymenu-widget.started", mark, sizeof mark) < 0) {
      rename(g_flashLog, p1);
      writeFile("/dev/shmem/carplaymenu-widget.started", "1\n", false);
    }
  }
  logLine("widget: loop start (CPA Refine " CPA_VERSION ")");
  unlink(kAlive);
  if (!guardAtStart()) {
    // off: the loop still runs (the owner may turn it on again; then the guard is fresh)
  }
  bool up = false, on = false, song = true, always = false, sport = true, sportRoute = true;
  // 1.4.0_Test: the RPM screen
  alignas(8) static Gauge gauge, gfresh;
  gauge.rpm = gauge.mode = -1;
  alignas(8) static cpg::RpmTrack track;  // 1.4.4_Test
  track.reset();
  u32 trackAt = 0, shownState = 0;
  int modeSeen = -1, bar16 = 0;
  u32 tBar = 0, tDraw16 = 0, lastKey = 0;  // the bar's last step; drawing + posting, ms x 16 averaged; what the last picture showed
  memset(&gauge, 0, sizeof gauge);
  alignas(8) static u32 shiftRpm[3];
  readShift(shiftRpm);
  u32 gaugeFps = 25, tSport = 0, tWant = 0, gPosted = 0, gPostMs = 0, gPostMax = 0;
  bool gaugeOn = false;  // the screen is the RPM one now
  u32 tCfg = 0, tAlive = 0, tPost = 0, tRenew = 0, nextTry = 0, fails = 0, seq = 0;
  u32 tRoute = 0, tLive = 0, postFails = 0, coverSeq = 0xffffffffu, cover2Seq = 0xffffffffu, coverKey = 0xffffffffu;
  u32 tSong = 0, tCount = 0, posted = 0;  // 1.3.3_Test: when the title last changed; the minute's count of pictures
  int genSeen = -1;
  bool liveOn = false, cfgRead = false, proven = false;  // proven: the HUD was open for a minute this boot
  // 1.3.6_Test: parked = the cluster has the picture on the instrument display: ours is off it. Moved away again within 5 s of coming
  // back, twice or more in a row: held 10 s, 20 s ... 60 s, so nothing of ours flickers over the dials
  bool parked = false;
  u32 tPark = 0, tBack = 0, tAsk = 0, quick = 0;
  alignas(8) static char songSeen[128];
  songSeen[0] = 0;
  alignas(8) static State st, fresh;
  alignas(8) static Shown shown, want;
  memset(&st, 0, sizeof st);
  for (;;) {
    sleepMs(gaugeOn ? 10 : 250);
    u32 now = nowMs();
    usbService(now);
    if (!cfgRead || now - tCfg >= 2000) {
      // 1.4.5_Test (the owner, 2026-12-24): the everyday screen (hud_widget) may be OFF and the RPM screen in Sport still come: one
      // switch without a route (hud_sport_rpm_off, menu page 711), one over a CarPlay route (hud_route_sport_off, page 731)
      bool base = cfgHas("hud_widget"), sp = !cfgHas("hud_sport_rpm_off"), sr = !cfgHas("hud_route_sport_off");
      bool o = base || sp || sr;
      if (cfgRead && o != on)
        logLine(o ? "widget: on (menu)" : "widget: off (menu)");
      if (o && !on) {  // turned on (again): a fresh guard, the failure note gone
        alignas(8) char p[160];
        cfgPath(p, sizeof p, "widget_failed");
        unlink(p);
      }
      on = o;
      // 1.4.1_Test (the owner, 2026-12-22): the everyday screen is the song or the RPM screen (menu page 711)
      bool al = base && cfgHas("hud_widget_rpm"), so = base && !al;
      if (!cfgRead || al != always || so != song || sp != sport || sr != sportRoute) {
        alignas(8) char b[128];
        snprintf(b, sizeof b, "widget: %s (menu); the RPM screen in Sport: %s, over a route: %s",
                 al ? "the RPM screen always" : so ? "the song" : "no everyday screen", sp ? "yes" : "no", sr ? "yes" : "no");
        logLine(b);
      }
      always = al;
      sport = sp;
      sportRoute = sr;
      song = so;
      gaugeFps = cfgNum("hud_gauge_fps", 25, 30);
      if (gaugeFps < 2)
        gaugeFps = 2;
      readShift(shiftRpm);
      cfgRead = true;
      tCfg = now;
    }
    if (readState(fresh))
      st = fresh;
    bool live = st.t && age(now, st.t) < 5000;  // the KOMBI worker writes at least once a second while CarPlay runs
    bool liveOpen = st.t && age(now, st.t) < 15000;
    if (st.have && live)
      tRoute = now ? now : 1;
    bool route = st.have || (tRoute && now - tRoute < 2000);  // 2 s after a route the HUD stays the KOMBI's (1.3.4_Test; 10 s before)
    // the guard: 60 s with the HUD open = this widget does not reset the unit
    if (liveOn && up && now - tLive >= 60000) {
      liveMark(false);
      liveOn = false;
      proven = true;
      logLine("widget: GUARD: the HUD open for a minute: good");
    }
    // the RPM screen: the plugin writes the RPM while the want file is fresh (its second number 1: always wanted, else only in Sport)
    bool gaugeCan = on && (always || sport || sportRoute) && (up ? liveOpen : live) && !st.bmw && fails < 6;  // a CarPlay route: gaugeShow (1.4.3_Test)
    // parked (the HUD off) with a song: nothing is written; without one it still is, else the widget would close and open again
    if (gaugeCan && !(parked && song && st.known) && now - tWant >= 500) {
      alignas(8) char wb[24];
      snprintf(wb, sizeof wb, "%u %d\n", now ? now : 1, always ? 1 : 0);
      writeFile(kGaugeWant, wb, false);
      tWant = now;
    }
    if (readGauge(gfresh))
      gauge = gfresh;
    // the drive mode is written at once when it changes, wanted or not, so the record's is the car's now whatever its age
    if (gauge.mode != modeSeen) {
      alignas(8) char b[80];
      snprintf(b, sizeof b, "widget: drive mode %d (1 .. 3 Sport, 4 Comfort)", gauge.mode);
      logLine(b);
      modeSeen = gauge.mode;
    }
    bool sportNow = route ? sportRoute : sport;
    if (!sportNow)
      tSport = 0;
    bool inSport = gaugeCan && sportNow && gauge.mode >= 1 && gauge.mode <= 3;
    if (inSport)
      tSport = now ? now : 1;
    bool gaugeShow = gaugeCan && ((always && !route) || (tSport && now - tSport < 1000));  // 1 s after Sport the song again
    bool wantOpen = on && (up ? liveOpen : live) && !st.bmw && fails < 6 && ((song && st.known && !route) || gaugeShow);
    if (up && !wantOpen) {
      const char *why = !on ? "off (menu)" : st.bmw ? "a BMW route, no cancel" : route ? "a CarPlay route: the KOMBI's own arrows"
                        : !gaugeShow && !(song && st.known) ? "no song, no RPM screen" : "CarPlay gone (no state for 15 s)";
      closeWhy(why, st);
      closeAll(!st.bmw);
      if (route && !st.bmw)
        releaseMark(true);  // given away on purpose: the KOMBI's arrows at once
      up = false;
      gaugeOn = false;
      if (liveOn) {  // a clean close: no reset came
        liveMark(false);
        liveOn = false;
      }
      continue;
    }
    if (!up) {
      gaugeOn = false;
      if (!wantOpen || now < nextTry)
        continue;
      logLine("widget: opening");
      liveMark(true);  // the guard: on the flash before the first call
      liveOn = true;
      tLive = now;
      if (!openAll(now)) {
        fails++;
        nextTry = nowMs() + (fails < 2 ? 10000u : fails < 3 ? 30000u : 300000u);
        alignas(8) char b[96];
        snprintf(b, sizeof b, "widget: not opened (%u in a row)%s", fails, fails >= 6 ? ": not again this boot" : "");
        logLine(b);
        liveMark(false);
        liveOn = false;
        continue;
      }
      parked = g_ss.sink != kHudSink;
      logLine(parked ? "widget: the HUD is off (the instrument display chosen): waiting, nothing shown"
                     : gaugeShow ? "widget: open: the HUD shows the RPM screen" : "widget: open: the HUD shows the song");
      up = true;
      quick = 0;
      tPark = tAsk = nowMs();
      tBack = 0;
      if (parked) {  // nothing of ours on the cluster: nothing to guard
        liveMark(false);
        liveOn = false;
      }
      fails = 0;
      postFails = 0;
      memset(&shown, 0, sizeof shown);
      shown.coverSeq = 0xfffffffeu;
      tPost = tRenew = tAlive = tCount = nowMs();
      posted = 0;
      // The KOMBI worker counts its arrows (gen) as it steps aside, while openAll runs: "our route start again" follows about 0.4 s
      // later and the HUD's bottom bar goes and comes once (the car, 2026-12-23). The owner likes it: left as it is (1.4.5)
      genSeen = (int)st.gen;
      tPost = 0;  // the first picture at once
      continue;
    }
    // open
    alive(now);  // every pass, so no wait of ours lets the CarPlay arrows come back
    tAlive = now;
    if (parked) {
      genSeen = (int)st.gen;
      bool ok = drain(g_ss.sinkFd, true);
      if (!ok || now - tAsk >= (now - tPark < 60000 ? 10000u : 20000u)) {
        ok = askSink();
        tAsk = nowMs();
      }
      if (!ok) {
        closeWhy("no DisplaySink while waiting for the HUD", st);
        closeAll(false);
        up = parked = false;
        nextTry = now + 10000;
        continue;
      }
      u32 hold = quick < 2 ? 0 : quick < 7 ? (quick - 1) * 10000 : 60000;
      if (g_ss.sink != kHudSink || now - tPark < hold)
        continue;
      if (!proven) {
        liveMark(true);
        liveOn = true;
      }
      if (!unpark()) {
        closeWhy("the HUD is back, but the guidance or the window refused", st);
        closeAll(true);
        up = parked = false;
        if (liveOn) {
          liveMark(false);
          liveOn = false;
        }
        fails++;
        nextTry = now + 10000;
        continue;
      }
      logLine(gaugeShow ? "widget: the HUD is back: the RPM screen again" : "widget: the HUD is back: the song again");
      parked = false;
      tLive = tBack = tRenew = tCount = nowMs();
      posted = postFails = 0;
      tPost = 0;
      continue;
    }
    if (genSeen >= 0 && (int)st.gen > genSeen && st.t) {  // the CarPlay arrows drew meanwhile: our route start again
      genSeen = (int)st.gen;
      if (!replayRoute()) {
        closeWhy("the route start after the CarPlay arrows refused", st);
        closeAll(!g_ss.broken && !st.bmw);
        up = false;
        fails++;
        nextTry = now + 10000;
        continue;
      }
      logLine("widget: the CarPlay arrows had drawn: our route start again");
      tPost = 0;
    }
    genSeen = (int)st.gen;
    if (!drain(g_ss.sinkFd, true) || !drain(g_ss.gFd, false)) {
      closeWhy("the cluster ended a connection", st);
      closeAll(!st.bmw);
      up = false;
      fails++;
      nextTry = now + 10000;
      continue;
    }
    if (g_ss.sink != kHudSink) {  // 1.3.6_Test
      park();
      parked = true;
      gaugeOn = false;  // 1.4.0_Test: the RPM screen too: back to the slow loop, chosen anew once the HUD is back
      tPark = tAsk = nowMs();
      quick = tBack && now - tBack < 5000 ? quick + 1 : 0;  // 1.4.0_Test: only after a return, not the first open
      if (liveOn) {
        liveMark(false);
        liveOn = false;
      }
      logLine("widget: the cluster moved the picture to the instrument display: taken off it until the HUD is back");
      continue;
    }
    if (now - tRenew >= 10000) {
      g_ss.renew();
      tRenew = now;
    }
    // the cover (1.3.4_Test, the owner): the song's first picture at once; its second only if the first does not decode; the note
    // if neither does. Later pictures of the same song are not decoded (rghook.c keeps no third)
    if (st.cover >= 0 && (u32)st.cover != coverSeq) {
      coverSeq = (u32)st.cover;
      cover2Seq = 0xffffffffu;
      g_coverOk = cpw_cover_load(kCover, g_cover) != 0;
      coverKey = coverSeq * 2u;
      logLine(g_coverOk ? "widget: album cover decoded (the song's first)" : "widget: the song's first cover not decoded: its second next");
    } else if (st.cover >= 0 && !g_coverOk && st.cover2 >= 0 && (u32)st.cover2 != cover2Seq) {
      cover2Seq = (u32)st.cover2;
      g_coverOk = cpw_cover_load(kCover2, g_cover) != 0;
      coverKey = cover2Seq * 2u + 1u;
      logLine(g_coverOk ? "widget: album cover decoded (the song's second: the first did not)"
                        : "widget: the song's second cover not decoded either: the note");
    } else if (st.cover < 0 && (g_coverOk || coverSeq != 0xffffffffu)) {
      g_coverOk = false;
      coverSeq = cover2Seq = 0xffffffffu;
    }
    // 1.4.0_Test: the RPM screen
    if (gaugeShow != gaugeOn) {
      gaugeOn = gaugeShow;
      alignas(8) char b[120];
      if (!gaugeOn && gPosted) {  // 1.4.1_Test: Sport may be short: how fast the HUD took them, at every end
        u32 ms = now - tCount;
        snprintf(b, sizeof b, "widget: RPM screen: %u pictures in %u.%u s (a post %u ms, at most %u)", gPosted, ms / 1000, ms / 100 % 10,
                 gPostMs / gPosted, gPostMax);
        logLine(b);
      }
      snprintf(b, sizeof b, "widget: %s", gaugeOn ? (always ? "the RPM screen" : "Sport: the RPM screen") : "the song again");
      logLine(b);
      tPost = 0;
      memset(&shown, 0, sizeof shown);
      shown.coverSeq = 0xfffffffeu;
      gPosted = gPostMs = gPostMax = 0;
      tCount = now;
      if (gaugeOn) {
        loadGaugePics();
        bar16 = 0;  // the bar comes up from 0
        track.reset();
        trackAt = 0;
        tBar = now;
        lastKey = 0;
      }
    }
    if (gaugeOn) {
      if (now - tCount >= 60000) {
        alignas(8) char b[200];
        snprintf(b, sizeof b, "widget: RPM screen: %u pictures in the last minute (a post %u ms, at most %u; drawn and posted in %u ms); now %d rpm, gear %d, mode %d",
                 gPosted, gPosted ? gPostMs / gPosted : 0u, gPostMax, tDraw16 / 16, gauge.rpm, gauge.gear, gauge.mode);
        logLine(b);
        gPosted = gPostMs = gPostMax = 0;
        tCount = now;
      }
      u32 dms = tDraw16 / 16, gap = dms < 12 ? 40u : dms < 20 ? 60u : dms < 40 ? 80u : 160u;
      if (gap < 1000u / gaugeFps)
        gap = 1000u / gaugeFps;
      // no value for 2 s: not known; but an engine that said 0 (stopped) sends nothing more
      int raw = gauge.t && (age(now, gauge.t) < 2000 || gauge.rpm == 0) ? gauge.rpm : -1, gearIs = cpg::gearView(gauge.gear), gearWas = track.gear;
      if (track.feed(now, gauge.t, raw, gearIs) && raw >= (int)shiftRpm[0])
        shiftUp(now, gearWas, gearIs);
      int showRpm = track.shown(now);
      bool blinking = showRpm >= (int)shiftRpm[1] && !track.hold();
      if (raw >= 0 && gauge.t != trackAt) {
        trackAt = gauge.t;
        shiftAdd(gauge.t, raw, showRpm, gearIs, blinking);
      }
      shiftWrite(now);
      // the lights, the blinking's start and end and the gear do not wait for the next picture's turn
      u32 state = (u32)cpg::litLights(showRpm, shiftRpm) << 8 | (u32)gearIs << 1 | (blinking ? 1u : 0u);
      if (!tPost || now - tPost >= gap || (state != shownState && now - tPost >= 30)) {
        shownState = state;
        alignas(8) static cpg::GaugeView gv;
        gv.rpm = showRpm;
        gv.gear = gearIs;
        gv.hold = !blinking;
        bar16 = cpg::easeBar(bar16, gv.rpm, now - tBar);
        tBar = now;
        gv.bar16 = bar16;
        gv.bar = g_gPics ? g_gBar : 0;
        gv.flashOn = ((now / 125u) & 1u) != 0;
        gv.shift[0] = shiftRpm[0];
        gv.shift[1] = shiftRpm[1];
        gv.red = shiftRpm[2];
        // what this picture would show: the bar to 1/8 px, the number to 50 rpm, the lights, the blinking, the gear, the settings
        bool blink = blinking && gv.flashOn;
        u32 key = ((u32)(cpg::barL64(gv.rpm > 0 ? bar16 : 0) / 8) << 18 | (u32)((gv.rpm + 25) / 50 & 255) << 10 | (u32)cpg::litLights(gv.rpm, gv.shift) << 6 |
                   (u32)gv.gear << 2 | (blink ? 2u : 0u) | (blinking ? 1u : 0u)) ^ (gv.shift[0] * 31u + gv.red) << 5;
        if (tPost && key == lastKey && now - tPost < 1000)
          continue;
        cpg::compose(g_hud, gv);
        u32 t0 = nowMs();
        if (!g_out.presentRaw(g_hud, ++seq)) {
          if (++postFails < 3) {
            logLine("widget: a post was refused: again");
            continue;
          }
          closeWhy("three posts refused in a row", st);
          closeAll(!g_ss.broken && !st.bmw);
          up = false;
          gaugeOn = false;
          fails++;
          nextTry = now + 10000;
          continue;
        }
        u32 t1 = nowMs(), dt = t1 - t0, all = t1 - now > 500 ? 500 : t1 - now;
        tDraw16 = tDraw16 - tDraw16 / 16 + all;
        lastKey = key;
        postFails = 0;
        gPosted++;
        gPostMs += dt;
        if (dt > gPostMax)
          gPostMax = dt;
        tPost = now ? now : 1;
      }
      continue;
    }
    // what the picture shows: the title, artist, cover and play state at once; the bar in 5 s steps
    memset(&want, 0, sizeof want);
    copyLine(want.title, sizeof want.title, st.title);
    copyLine(want.artist, sizeof want.artist, st.artist);
    want.statusPlaying = st.status;
    want.coverSeq = g_coverOk ? coverKey : 0xffffffffu;
    want.bar = 1;  // 1.3.4_Test: the bar is part of the song info
    // 1.3.3_Test: a new song waits for its cover (the car: "cover no" then the cover); 1.3.4_Test: up to 3 s, and while the first
    // did not decode, for the second too
    if (!sameText(want.title, songSeen)) {
      copyLine(songSeen, sizeof songSeen, want.title);
      tSong = now ? now : 1;
    }
    bool coverWait = !g_coverOk && (st.cover < 0 || st.cover2 < 0) && tSong && now - tSong < 3000 && tPost;
    if (now - tCount >= 60000) {
      alignas(8) char b[120];
      snprintf(b, sizeof b, "widget: %u pictures posted in the last minute", posted);
      logLine(b);
      posted = 0;
      tCount = now;
    }
    bool changed = !sameShown(want, shown);
    if (!(changed && coverWait) && ((changed && now - tPost >= 400) || !tPost || now - tPost >= 5000)) {
      compose(st, true);
      if (!g_out.presentRaw(g_hud, ++seq)) {
        if (++postFails < 3) {  // one refused post is not the end: twice more first
          logLine("widget: a post was refused: again");
          continue;
        }
        closeWhy("three posts refused in a row", st);
        closeAll(!g_ss.broken && !st.bmw);
        up = false;
        fails++;
        nextTry = now + 10000;
        continue;
      }
      postFails = 0;
      posted++;
      if (changed) {
        alignas(8) char b[220], t[64];
        logTitle(t, sizeof t, st.title);
        snprintf(b, sizeof b, "widget: picture posted: \"%s\" (%s, cover %s, %u / %u s)", t, st.status == 1 ? "playing" : "paused",
                 g_coverOk ? "yes" : "no", st.pos / 1000u, st.dur / 1000u);
        logLine(b);
      }
      shown = want;
      tPost = now ? now : 1;
    }
  }
}

}  // namespace cpwl
