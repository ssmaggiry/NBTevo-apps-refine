// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// rgkombi.cpp — part of librghook-kombi.so (with rghook.c built with RGHOOK_KOMBI): CarPlay directions to an Ethernet KOMBI (G-series,
// J29), from mm-ipod. The installer installs this variant as librghook.so when its probe (libcpprobe.so) finds the KOMBI; MOST cars get
// the plain librghook.so, without any of this.
//
// The KOMBI's route-guidance service (SOME/IP 0xB006, kombi.h) is driven from here, not from the menu plugin, so it works with the
// installer's HUD-only mode (no menu plugin; the default on iDrive 6, which is what the KOMBI cars have) as well as with the full one.
//   * rghook.c calls rgk_kick() after every route-guidance message; the first starts the worker thread (mm-ipod's own threads never
//     wait on the network).
//   * every 500 ms: the state from rg_view_get(), while "CarPlay directions in HUD" is on (carplaymenu/hud_guidance), into
//     kombi::Output (route graph, in-place updates, distance, lanes, cancel).
//   * gaps in the guidance keep the arrow (1.3.1): iOS sends route state 0 between a reroute and the new route and for a moment during
//     a route (mib2q-carplay-rgi: "periodically during active navigation"); each one cleared the KOMBI and drew the whole graph again,
//     the arrow and lane row going off and on. Now the arrow stays up to kGapMs, as NBT-AAD's grace_s (car-proven, 8 s), before the
//     cancel; Arrived (2), "CarPlay directions in HUD" off and a new session still end it at once. A maneuver whose own data has not
//     arrived yet (0x5201 names it before its 0x5202) is waited for up to kUnknownMs instead of drawing a straight arrow for it
//     (1.6.3: kUnknownHoldMs while an arrow is shown, which stays).
//   * the worker runs at priority 10 at most (it inherits the iAP2 reader thread's, and so did sloginfo): KOMBI frames are not urgent.
//   * mm-ipod lives for one CarPlay session (Connectivity starts it per session). A session that ends with an arrow shown would leave
//     it on the cluster, so while one is shown the file kMarker holds this process's pid, and a watcher (rg_watch_once in rghook.c,
//     outliving mm-ipod) waits for the pid to end and then runs libcpprobe.so with CPM_CLEAR=<pid>: the factory cancel, only if the
//     marker still names that pid (a new session's arrow is left alone). A new worker also clears a marker it finds before it draws.
//   * the BMW navigation wins: while it guides a route (seen in the system log, `sloginfo -w`, as NBT-AAD does) nothing is sent and
//     our state is forgotten without a cancel (the factory graph replaces ours); when its route ends, CarPlay's arrow comes back with a
//     whole graph. A CarPlay route started while a BMW route runs takes over (as NBT-AAD: the driver chose it).
// Test hooks (tests/test_rgkombi.py): RGHOOK_KOMBI=a.b.c.d:port, RGHOOK_CFG=<switch folder>, RGHOOK_MARKER=<file>, RGHOOK_NO_WATCH=1,
// RGHOOK_SLOG=<file> (read instead of sloginfo), RGHOOK_SLOG_SETTLE_MS.
// The menu plugin (hud.h) only draws on a MOST HUDTerminal, which a KOMBI car does not have: one sender.
#ifdef KOMBI_HOST
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <pthread.h>
#include <time.h>
#include <unistd.h>
#else
extern "C" {
char *getenv(const char *);
int getpid(void);
int snprintf(char *, unsigned long, const char *, ...);
int spawn(const char *, int, const int *, const void *, char *const *, char *const *);
int pipe(int *);
int open(const char *, int, ...);
int pthread_create(int *, const void *, void *(*)(void *), void *);
struct rgk_timespec {
  long sec, nsec;
};
int clock_gettime(int, struct rgk_timespec *);
}
#endif
#include "kombi.h"
#include "rgview.h"

#ifndef KOMBI_HOST
extern "C" {  // clang's EABI helpers for aligned block copies; QNX's libc.so.3 does not export them
__attribute__((visibility("hidden"))) void __aeabi_memcpy8(void *d, const void *s, __SIZE_TYPE__ n) {
  memcpy(d, s, n);
}
__attribute__((visibility("hidden"))) void __aeabi_memcpy4(void *d, const void *s, __SIZE_TYPE__ n) {
  memcpy(d, s, n);
}
__attribute__((visibility("hidden"))) void __aeabi_memcpy(void *d, const void *s, __SIZE_TYPE__ n) {
  memcpy(d, s, n);
}
__attribute__((visibility("hidden"))) void __aeabi_memclr8(void *p, __SIZE_TYPE__ n) {
  memset(p, 0, n);
}
__attribute__((visibility("hidden"))) void __aeabi_memclr4(void *p, __SIZE_TYPE__ n) {
  memset(p, 0, n);
}
__attribute__((visibility("hidden"))) void __aeabi_memclr(void *p, __SIZE_TYPE__ n) {
  memset(p, 0, n);
}
}
#endif

namespace {

typedef unsigned u32;
typedef unsigned short u16;
typedef unsigned char u8;
const char *const kCfg = "/var/opt/hmi/data/rw/carplaymenu";
const char *const kMarker = RG_KOMBI_MARKER;

kombi::Output g_out;
volatile int g_started;
const u32 kGapMs = 5000;      // guidance gap kept on the KOMBI (NBT-AAD grace_s 8 s; CPA Refine 1.3.4_Test: 5 s, the owner: in the
                              // car every gap so far was the route's end, and the widget came back 18 s after it)
const u32 kUnknownMs = 3000;  // a current maneuver without its data waited for
// 1.6.3 (J29 / A90 Supra, Google Maps and Apple Maps: wrong arrows, flickering): with an arrow shown, a maneuver without its data
// is waited for up to kUnknownHoldMs and the arrow shown stays meanwhile; until 1.6.2 it became straight on after kUnknownMs and
// the real arrow came back when the data did (straight on, then the turn: the wrong arrow, and a redraw more)
const u32 kUnknownHoldMs = 8000;

// CPA Refine 1.1.1 (the owner: "the logs are in standard time"): the head unit's clock runs in UTC; the log lines carry Korean time
// (UTC+9, no daylight saving), as the other NBT Apps Refine logs (taxi_time.h)
const long kKstSec = 9 * 3600;

#ifdef KOMBI_HOST
u32 nowMs() {
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  return (u32)(t.tv_sec * 1000 + t.tv_nsec / 1000000);
}
u32 daySec() {
  struct timespec t;
  clock_gettime(CLOCK_REALTIME, &t);
  return (u32)((t.tv_sec + kKstSec) % 86400);
}
#else
u32 nowMs() {
  rgk_timespec t;
  clock_gettime(2 /* CLOCK_MONOTONIC */, &t);
  return (u32)(t.sec * 1000 + t.nsec / 1000000);
}
u32 daySec() {
  rgk_timespec t;
  clock_gettime(0 /* CLOCK_REALTIME */, &t);
  return (u32)((t.sec + kKstSec) % 86400);
}
#endif
// 1.6.3: the KOMBI's lines carry the head unit's time of day, so that what the cluster and the HUD showed can be lined up
// with what was sent (the J29 / A90 Supra's speed limit sign: see Output::showManeuver)
void stampLog(const char *s) {
  char b[260];
  u32 d = daySec();
  snprintf(b, sizeof b, "%02u:%02u:%02u KST %s", d / 3600, d / 60 % 60, d % 60, s);
  rg_log_line(b);
}

// v1.9.01 G series only (the G30 owner's "D1" trace of what goes to the KOMBI and back), with debug_log; observation only. At most
// 12000 lines a session.
static u32 d1Count = 0;
static bool d1Allowed() {
  if (!rg_debug_log()) return false;
  if (d1Count >= rg_g30_value(CC_D1)) {
    if (d1Count == rg_g30_value(CC_D1)) { ++d1Count; stampLog("D1 LIMIT reached; later diagnostic events omitted"); }
    return false;
  }
  ++d1Count;
  return true;
}
static void d1Log(const char *msg) {
  char b[1100];
#ifdef KOMBI_HOST
  struct timespec t = {};
  clock_gettime(CLOCK_REALTIME, &t);
  u32 utc = (u32)((t.tv_sec + kKstSec) % 86400), ms = (u32)t.tv_nsec / 1000000;
#else
  rgk_timespec t = {};
  clock_gettime(0, &t);
  u32 utc = (u32)((t.sec + kKstSec) % 86400), ms = (u32)t.nsec / 1000000;
#endif
  snprintf(b, sizeof b, "D1 %02u:%02u:%02u.%03u KST mono_ms=%u %s", utc/3600, utc/60%60, utc%60, ms, nowMs(), msg);
  rg_log_line(b);
}
static void d1Context(const char *event, u32 idx, u32 metres, u32 lanes, u32 pos, u32 m0, u32 span) {
  if (!d1Allowed()) return;
  char b[220];
  snprintf(b, sizeof b, "CTX %s idx=%u metres=%u lanes=%u pos=%u anchor_m0=%u span=%u", event, idx, metres, lanes, pos, m0, span);
  d1Log(b);
}
static void d1Frame(const char *event, u16 method, u16 sess, const u8 *body, u32 len) {
  if (!d1Allowed()) return;
  char b[900];
  unsigned type = 0, idx = 0;
  const bool tx = event[0]=='T' && body;
  if (tx) { type = kombi::modelType(body,len); idx = kombi::modelIndex(body,len); }
  int k = snprintf(b, sizeof b, "%s method=0x%04x session=%u len=%u type=%u idx=%u", event, (unsigned)method, (unsigned)sess, len, type, idx);
  if (tx && method == 9 && type == 17 && len >= 30)
    k += snprintf(b+k, sizeof b-k, " position_m=%u", kombi::f64ToU(body+22));
  if (tx && method == 10 && type == 29 && len >= 31)
    k += snprintf(b+k, sizeof b-k, " maneuver_pos_m=%u", kombi::f64ToU(body+23));
  if (tx && method == 10 && type == 15 && len >= 58)
    k += snprintf(b+k, sizeof b-k, " lane_ref_bytes=%u", kombi::getU32(body+54));
  if (tx && method == 9 && type == 33 && len > 30)
    k += snprintf(b+k, sizeof b-k, " guidance_state_byte=%u", (unsigned)body[30]);
  // Only navigation control/model frames; no road-name text frames. Bounded hex prefix.
  if (tx && (method==9 || method==10 || method==16)) {
    const char *hex="0123456789abcdef";
    u32 lim=len>256?256:len;
    k += snprintf(b+k,sizeof b-k," hex%s=",lim<len?"_prefix":"");
    for (u32 i=0;i<lim && k+2<(int)sizeof b;i++) {b[k++]=hex[body[i]>>4]; b[k++]=hex[body[i]&15];}
    b[k]=0;
  } else if (!tx && body && len >= 16) {
    snprintf(b+k,sizeof b-k," reply_type=0x%02x reply_code=0x%02x",(unsigned)body[14],(unsigned)body[15]);
  }
  d1Log(b);
}

const char *env(const char *n) {
  const char *v = getenv(n);
  return v && *v ? v : 0;
}
bool exists(const char *path) {
  char b[4];
  return rg_file_read(path, b, sizeof b) >= 0;
}
void logLine(const char *fmt, const char *a = "", int n = 0) {
  char b[200];
  snprintf(b, sizeof b, fmt, a, n);
  stampLog(b);
}

// ---- the BMW navigation's routes, from the system log -------------------------------------------------------------------------
// NBT-AAD's FactoryRouteWatch (nav_core.cpp; NavNBTEvoController / MapViewer lines, car-seen on a J29 2026-10-31): "RouteGuidanceStarted"
// = a route is active; it ends with "disable route: routeId N" for the route shown since that start ("NaviRouteVisibleInMap
// sourceHandle = N"). A start is followed ~1 s later by a disable of the OLD preview route, so a bare disable does not end it. Lines in
// the first settle ms after the log opens are its backlog dump and are skipped.
const char *findStr(const char *s, const char *p) {
  for (; *s; s++) {
    u32 i = 0;
    while (p[i] && s[i] == p[i])
      i++;
    if (!p[i])
      return s;
  }
  return 0;
}
struct RouteWatch {
  bool active, haveFirst;
  u32 tFirst, settleMs;
  char route[24];
  void reset() {
    active = haveFirst = false;
    route[0] = 0;
  }
  void release() {
    active = false;
    route[0] = 0;
  }
  void line(const char *s, u32 now) {
    if (!haveFirst) {
      haveFirst = true;
      tFirst = now;
    }
    if (now - tFirst < settleMs)
      return;
    if (findStr(s, "RouteGuidanceStarted")) {
      active = true;
      route[0] = 0;
      return;
    }
    static const char kVis[] = "NaviRouteVisibleInMap sourceHandle = ", kDis[] = "disable route: routeId ";
    const char *p = findStr(s, kVis);
    if (p && active) {
      p += sizeof kVis - 1;
      u32 n = 0;
      while (p[n] >= '0' && p[n] <= '9' && n + 1 < sizeof route) {
        route[n] = p[n];
        n++;
      }
      if (n)
        route[n] = 0;
      return;
    }
    p = findStr(s, kDis);
    if (p && active && route[0]) {
      p += sizeof kDis - 1;
      u32 n = 0;
      while (route[n] && p[n] == route[n])
        n++;
      if (!route[n] && !(p[n] >= '0' && p[n] <= '9'))
        release();
    }
  }
};
// `sloginfo -w` on a pipe (QNX spawn: its stdout = the pipe, non-blocking on our side), or RGHOOK_SLOG's file (tests). Ends with
// mm-ipod (the next write gets SIGPIPE). Restarted 10 s after it ended; no sloginfo: logged once, tried again every 60 s.
struct Slog {
  int fd;
  bool file, noted;
  u32 nextTry;
  u32 n;
  char buf[512];
  RouteWatch w;
  void init() {
    fd = -1;
    file = false;
    noted = false;
    nextTry = 0;
    n = 0;
    w.reset();
    const char *ms = env("RGHOOK_SLOG_SETTLE_MS");
    w.settleMs = 3000;
    if (ms) {
      u32 v = 0;
      while (*ms >= '0' && *ms <= '9')
        v = v * 10 + (u32)(*ms++ - '0');
      w.settleMs = v;
    }
  }
  void start(u32 now) {
    const char *f = env("RGHOOK_SLOG");
    if (f) {
      fd = open(f, 0);
      file = true;
      if (fd < 0)
        nextTry = now + 1000;
      return;
    }
#ifdef KOMBI_HOST
    if (!noted) {
      stampLog("kombi: no system log on this host: no BMW-route yield");
      noted = true;
    }
    nextTry = now + 60000;
#else
    int p[2];
    if (pipe(p) != 0) {
      nextTry = now + 60000;
      return;
    }
    fcntl(p[0], kombi::kFSetfl, fcntl(p[0], kombi::kFGetfl, 0) | kombi::kNonblock);
    // CPA Refine 1.3.2_Test (NEXTHUD FULL-slim2 / AGENTS.md, the 8-byte rule): everything handed to spawn() 8-byte aligned; the
    // inheritance struct as an unsigned long long array (a G30's mm-ipod died with SIGBUS in libc's spawn() on a byte array)
    alignas(8) int map[3] = { -1, p[1], -1 };  // the child's stdin and stderr closed, stdout the pipe
    alignas(8) static unsigned long long inherit[64];  // struct inheritance, all zero: defaults
    alignas(8) static char a0[] = "sloginfo";
    alignas(8) static char a1[] = "-w";
    alignas(8) static char *const argv[] = { a0, a1, 0 };
    alignas(8) static char e0[] = "PATH=/bin:/usr/bin:/proc/boot";
    alignas(8) static char *const envp[] = { e0, 0 };
    alignas(8) static const char kP0[] = "/usr/bin/sloginfo", kP1[] = "/bin/sloginfo", kP2[] = "/proc/boot/sloginfo";
    alignas(8) static const char *const kPaths[] = { kP0, kP1, kP2 };
    int pid = -1;
    for (u32 i = 0; i < 3 && pid == -1; i++)
      pid = spawn(kPaths[i], 3, map, inherit, argv, envp);
    close(p[1]);
    if (pid == -1) {
      close(p[0]);
      if (!noted) {
        stampLog("kombi: sloginfo not started: no BMW-route yield (do not start a BMW route while CarPlay guides)");
        noted = true;
      }
      nextTry = now + 60000;
      return;
    }
    fd = p[0];
    logLine("kombi: BMW-route watch: sloginfo -w (pid %s%d)", "", pid);
#endif
  }
  // reads what is there; false = nothing more for now
  void poll(u32 now) {
    if (fd < 0) {
      if ((int)(now - nextTry) >= 0)
        start(now);
      if (fd < 0)
        return;
    }
    for (int rounds = 0; rounds < 64; rounds++) {
      char t[256];
      long r = rg_fd_read(fd, t, sizeof t);
      if (r == 0 && !file) {  // sloginfo ended
        close(fd);
        fd = -1;
        nextTry = now + 10000;
        w.haveFirst = false;
        stampLog("kombi: sloginfo ended: the BMW-route watch restarts in 10 s");
        return;
      }
      if (r <= 0)
        return;  // nothing waiting (or the end of the test file)
      for (long i = 0; i < r; i++) {
        if (t[i] == '\n') {
          buf[n] = 0;
          w.line(buf, now);
          n = 0;
        } else if (n + 1 < sizeof buf)
          buf[n++] = t[i];
      }
    }
  }
};


// ---- CPA Refine 1.3.2_Test: the safe-drive HUD widget's side in mm-ipod (the handover of NEXTHUD G30-NEXTHUD v1.0 beta,
// G30-ID6/NEXTHUD rgkombi.cpp nhWrite / nhAlive, PolyForm Noncommercial: the "기존 경로 안내" way) -------------------------------
// The widget (libcpprobe.so CPM_WIDGET=1, src/widget.h, started once a boot by boot.sh) draws the song screen into the HUD's picture
// while no route runs. This worker:
//   * writes the state file kCpwState while the widget may show anything (hud_widget, or one of its Sport switches: cpwOn, read every 2 s): t (this worker's monotonic ms, so a
//     stale file shows), the route (have: CarPlay guiding, its gap included; bmw: the BMW navigation guiding), the song (title,
//     artist, status, length, position now, the cover's number when it belongs to this song) and gen (how often the CarPlay arrows
//     drew while the widget's alive file was fresh). On a change, at most every 500 ms, and once a second anyway; "end" last.
//   * steps aside while the widget's alive file is fresh (under 10 s): nothing of ours goes to the KOMBI, our arrow and marker
//     are dropped (the widget holds the guidance instance). When the widget gives the HUD back on purpose (a route starts: it
//     writes kCpwRelease and drops its alive file) the arrows go at once; any other end (a refused open) waits the 10 s.
// Statics only, every buffer 8-aligned (NEXTHUD AGENTS.md: the 8-byte rule).
alignas(8) const char kCpwState[] = "/dev/shmem/carplaymenu-widget.state";
alignas(8) const char kCpwAlive[] = "/dev/shmem/carplaymenu-widget.alive";
alignas(8) const char kCpwRelease[] = "/dev/shmem/carplaymenu-widget.release";
alignas(8) u32 g_cpwGen;
__attribute__((noinline)) void cpwClean(char *s) {
  for (; *s; s++)
    if (*s == '\n' || *s == '\r')
      *s = ' ';
}
__attribute__((noinline)) bool cpwOn(u32 now, const char *cfg) {
  alignas(8) static u32 tRead;
  alignas(8) static bool read, on;
  if (!read || now - tRead >= 2000) {
    alignas(8) static char p[170];
    snprintf(p, sizeof p, "%s/hud_widget", cfg);
    bool o = exists(p);
    if (!o) {  // 1.4.5_Test: OFF, but the RPM screen in Sport may come (src/widget.h reads the same switches)
      snprintf(p, sizeof p, "%s/hud_sport_rpm_off", cfg);
      o = !exists(p);
    }
    if (!o) {
      snprintf(p, sizeof p, "%s/hud_route_sport_off", cfg);
      o = !exists(p);
    }
    if (read && o != on)
      stampLog(o ? "widget: on (menu)" : "widget: off (menu)");
    on = o;
    read = true;
    tRead = now;
  }
  return on;
}
__attribute__((noinline)) void cpwWrite(u32 now, const char *cfg, bool have, bool bmw) {
  if (!cpwOn(now, cfg))
    return;
  alignas(8) static rg_np np;
  memset(&np, 0, sizeof np);
  bool known = rg_np_get(&np) != 0;
  cpwClean(np.title);
  cpwClean(np.artist);
  u32 pos = np.pos;
  if (np.pos_known && np.status == 1 && np.pos_at && now - np.pos_at < 86400000u)
    pos += now - np.pos_at;  // playing: the position moves on from where the iPhone last said
  if (np.dur && pos > np.dur)
    pos = np.dur;
  int cover = np.cover, cover2 = np.cover2;  // 1.3.4_Test: this song's first and second picture (rghook.c np_cover_done), -1 none
  alignas(8) static char buf[600], prev[600];
  alignas(8) static u32 tLast;
  // the position in whole seconds for the change test (it moves every tick while playing)
  int n = snprintf(buf, sizeof buf,
                   "have=%d\nbmw=%d\nknown=%d\ntitle=%s\nartist=%s\nstatus=%u\ndur=%u\npos_known=%u\ncover=%d\ncover2=%d\ngen=%u\n",
                   have ? 1 : 0, bmw ? 1 : 0, known && np.title[0] ? 1 : 0, np.title, np.artist, np.status, np.dur, np.pos_known,
                   cover, cover2, g_cpwGen);
  if (n <= 0 || (u32)n + 40 >= sizeof buf)
    return;
  bool same = true;  // no memcmp: nothing new imported into mm-ipod
  for (u32 i = 0; i <= (u32)n && same; i++)
    same = buf[i] == prev[i];
  if (same && now - tLast < 1000)
    return;
  if (!same && tLast && now - tLast < 500)
    return;
  memcpy(prev, buf, (u32)n + 1);
  alignas(8) static char out[680];
  snprintf(out, sizeof out, "t=%u\n%spos=%u\nend\n", now, buf, pos);
  rg_file_write(kCpwState, out);
  tLast = now;
}
// the widget shows its picture: its own nowMs (the same monotonic clock) in kCpwAlive about every second
__attribute__((noinline)) bool cpwAlive(u32 now) {
  alignas(8) static char b[24], rb[8];
  alignas(8) static u32 lastT;
  int n = rg_file_read(kCpwAlive, b, sizeof b);
  u32 t = 0;
  for (int i = 0; i < n && b[i] >= '0' && b[i] <= '9'; i++)
    t = t * 10 + (u32)(b[i] - '0');
  if (n > 0 && t)
    lastT = t;
  if (n < 0 && rg_file_read(kCpwRelease, rb, sizeof rb) >= 0)
    lastT = 0;  // given back on purpose (a route starts): the arrows at once
  return lastT && (int)(now - lastT) < 10000;
}

void *worker(void *) {
  kombi::g_log = stampLog;
  kombi::g_debug = rg_debug_log;
  {
    int was = rg_lower_priority(10);
    if (was > 10)
      logLine("kombi: worker priority %s%d -> 10", "", was);
  }
  g_out.init();
  const char *a = env("RGHOOK_KOMBI");
  u8 ip[4];
  u16 port;
  if (a && kombi::parseAddr(a, ip, port))
    g_out.c.init(ip, port, 3000);
  const char *cfg = env("RGHOOK_CFG"), *marker = env("RGHOOK_MARKER");
  if (!marker)
    marker = kMarker;
  char enabled[160];
  snprintf(enabled, sizeof enabled, "%s/hud_guidance", cfg ? cfg : kCfg);
  stampLog("kombi: CarPlay directions to the Ethernet KOMBI (SOME/IP 0xB006), from mm-ipod");
  {  // v1.9.01: kombi_g, the menu's car type "BMW G series (Ethernet cluster)" (cpm.cpp setCar), read once per CarPlay session
    char p[170];
    snprintf(p, sizeof p, "%s/kombi_g", cfg ? cfg : kCfg);
    kombi::gSeries() = exists(p) || rg_g_series();  // CPA Refine: always (rghook.c rg_g_series)
    if (kombi::gSeries()) {
      kombi::lanesWithin() = 0;  // the lane row at any distance (kombi_lanes_within below still decides when it is there)
      kombi::g_d1_frame = d1Frame;
      kombi::g_d1_context = d1Context;
    }
  }
  {  // The street's width in the windscreen HUD (kombi.h fitRoad), read once per CarPlay session. kombi_road_ruler: a row of digits
     // instead of every street; kombi_road_max: how many of them the HUD showed whole, 8..60 (else kombi::kRoadDigits)
    char p[170], nb[16];
    snprintf(p, sizeof p, "%s/kombi_road_max", cfg ? cfg : kCfg);
    int n = rg_file_read(p, nb, sizeof nb);
    u32 val = 0;
    for (int q = 0; q < n && q < 3 && nb[q] >= '0' && nb[q] <= '9'; q++)
      val = val * 10 + (u32)(nb[q] - '0');
    kombi::g_roadDigits = val >= 8 && val <= 60 ? val : 0;
    if (kombi::g_roadDigits)
      logLine("kombi: street at most %s%d digits wide (kombi_road_max)", "", (int)val);
    // 1.6.1 (bugfinderx issue #3): kombi_lanes_within, the metres from the turn within which the lane row shows (0 = at any
    // distance, as until 1.6.0; else 100..5000; default 800)
    snprintf(p, sizeof p, "%s/kombi_lanes_within", cfg ? cfg : kCfg);
    n = rg_file_read(p, nb, sizeof nb);
    val = 0;
    int digits = 0;
    for (int q = 0; q < n && q < 4 && nb[q] >= '0' && nb[q] <= '9'; q++, digits++)
      val = val * 10 + (u32)(nb[q] - '0');
    if (digits && (val == 0 || (val >= 100 && val <= 5000))) {
      kombi::lanesWithin() = val;
      logLine("kombi: lane row %s%d m from the turn at most, 0 = any (kombi_lanes_within)", "", (int)val);
    }
    snprintf(p, sizeof p, "%s/kombi_road_ruler", cfg ? cfg : kCfg);
    kombi::g_ruler = exists(p);
    if (kombi::g_ruler)
      stampLog("kombi: digits instead of the street (kombi_road_ruler): the count of whole ones in the HUD goes into "
               "kombi_road_max");
  }
  if (kombi::gSeries() && rg_g30_profile_valid()) kombi::lanesWithin() = rg_g30_value(CC_WITHIN);
  char mine[16];
  snprintf(mine, sizeof mine, "%d\n", (int)getpid());
  char old[16];
  if (rg_file_read(marker, old, sizeof old) > 0) {  // a session that ended with an arrow shown, and no watcher cleared it
    for (char *q = old; *q; q++)
      if (*q == '\n')
        *q = 0;
    bool ok = g_out.c.cancel(g_out.g);
    logLine(ok ? "kombi: arrow of an earlier session (pid %s) cleared" : "kombi: arrow of an earlier session (pid %s) not cleared",
            old);
    if (ok)
      rg_file_unlink(marker);
  }
  if (kombi::gSeries()) {
    char msg[250];
    snprintf(msg,sizeof msg,"G30CC1 profile=%d lane=%u man=%u feed=%u worker=%u hold=%u away=%u graph=%u within=%u D1=%u D2=%u trace=%u b3=%u fallback=%u debug=%u",rg_g30_profile_valid(),rg_g30_value(CC_LANE),rg_g30_value(CC_MAN),rg_g30_value(CC_FEED),rg_g30_value(CC_WORKER),rg_g30_value(CC_HOLD),rg_g30_value(CC_AWAY),rg_g30_value(CC_GRAPH),kombi::lanesWithin(),rg_g30_value(CC_D1),rg_g30_value(CC_D2),rg_g30_value(CC_TRACE),rg_g30_value(CC_B3),rg_g30_value(CC_FALLBACK),rg_g30_value(CC_DEBUG));
    stampLog(msg);
  }
  // CPA Refine 1.1.4: no song without a route (1.1.0 - 1.1.3 showed it as an arrow-less maneuver: the KOMBI always drew a unit
  // beside it, every unit byte 0-254 tried in the car 2026-12-16); the song shows on a route only, in place of the street
  bool watching = false, prevHave = false, yielded = false, everActive = false, inGap = false, waiting = false;
  bool outputOff = false;  // CPA Refine 1.4.8_Test: nothing more goes to the KOMBI this session (this worker ended here before)
  u32 lastActive = 0, waitSince = 0, waitIdx = 0;
  u32 traceIdx = ~0u, traceEpoch = ~0u, traceCount = 0;
  int traceAction = -1;
  u32 lateIdx = ~0u;
  static Slog slog;
  slog.init();
  for (;;) {
    usleep(kombi::gSeries() ? rg_g30_value(CC_WORKER)*1000 : 500000);  // G series: configured worker interval; other cars 500 ms
    rg_view v;
    u32 now = nowMs();
    // CPA Refine 1.1.0: the song switch, every second (the menu's change applies within a second)
    static u32 swAt;
    static bool songOff;
    if (!swAt || now - swAt >= 1000) {
      swAt = now ? now : 1;
      char p[170];
      snprintf(p, sizeof p, "%s/hud_song_off", cfg ? cfg : kCfg);
      songOff = exists(p);
    }
    // CPA Refine 1.1.0: a new song (rg_song counts changes; the session's first song is not one) on a route: the street line
    static char title[128], artist[128];
    static unsigned seen;
    unsigned seq = 0;
    bool songKnown = rg_song(title, artist, sizeof title, &seq) && title[0];
    if (songKnown && seq != seen) {
      seen = seq;
      if (!songOff) {
        kombi::songSet(title, artist, now);
        if (rg_debug_log()) {
          char b[260];
          snprintf(b, sizeof b, "CPA Refine: new song: %s (%s, %u ms)", kombi::g_song.text,
                   kombi::g_song.steps ? "scrolls" : "fits", kombi::g_song.start ? kombi::songTotalMs() : 0);
          stampLog(b);
        }
      }
    }
    if (songOff)
      kombi::g_song.start = 0;
    bool on = exists(enabled), got = on && rg_view_get(&v), active = got && v.active;
    if (active) {
      lastActive = now;
      everActive = true;
    }
    // 1.4.6 (ghackt issue #5, G30 rghook.log: route state 1, 0, 3, 0, 3, 0, 3, 1, ... all through a route): Loading / Locating
    // within a route is the route going on, so it restarts the gap's 8 s too. Until 1.4.6 only Route Set did, the time in Loading
    // counted, and a route that kept going 0 / 3 / 0 was "ended" every few seconds: the arrow went off until the next maneuver.
    if (got && everActive && v.hold)
      lastActive = now;
    // a gap: not guiding now, but it was less than kGapMs ago and the route did not end (Arrived) or wait (Loading / Locating)
    // CPA Refine 1.1.0 (KakaoNavi, 2026-12-16 08:30 KST: the destination flag stayed 8 s after the arrival): Kakao ends a route with
    // state 0, not 2 (Arrived). State 0 while the destination is the maneuver shown and 300 m or less away is the arrival: cleared at once.
    bool arrivedLike = got && !active && v.rs == 0 && (v.type == 10 || v.type == 12) && v.dist <= 300;
    bool gap = !active && got && everActive && !v.hold && v.rs != 2 && !arrivedLike && now - lastActive < kGapMs;
    bool have = active || gap;
    // within a route (a gap, or Loading / Locating after guidance): the arrow is kept and still updated from what the
    // iPhone sends (distance, the next maneuver), as while guiding (1.4.6); before, nothing was sent until Route Set came back
    bool within = gap || (got && everActive && v.hold && v.rs != 2);
    slog.poll(now);
    bool started = have && !prevHave;
    prevHave = have;
    if (started)
      g_out.newRoute();
    // CPA Refine 1.3.2_Test: the widget's state file. 1.4.8_Test: also once the output is off (this worker used to end there, and the
    // widget with it: no song, no RPM screen); no arrow can come then, so no route is named and the song may show
    cpwWrite(now, cfg ? cfg : kCfg, (have || within) && !outputOff && !g_out.resting(now), slog.w.active);
    if (outputOff)
      continue;
    if (slog.w.active && started && !g_out.frNeedsClear && !g_out.frWaiting) {
      slog.w.release();
      stampLog("kombi: BMW-route yield released: a new CarPlay route");
    }
    if (slog.w.active) {  // the BMW navigation guides: its graph replaces ours, no cancel
      if (!yielded) {
        stampLog("kombi: BMW navigation route: CarPlay arrows step aside");
        g_out.reset();
        if (g_out.frNeedsClear || g_out.frWaiting) {
          g_out.frNeedsClear = g_out.frWaiting = false;
          g_out.frSpent = true;
          stampLog("FR-01: recovery abandoned for BMW route; no cancel sent");
        }
        g_out.c.closeFd();
        rg_file_unlink(marker);
        yielded = true;
      }
      continue;
    }
    if (yielded) {
      stampLog("kombi: BMW route ended: CarPlay arrows back");
      yielded = false;
    }
    {  // CPA Refine 1.3.2_Test: the widget draws the HUD (its alive file is fresh): nothing of ours goes to the KOMBI meanwhile
      alignas(8) static bool cpwYielded;
      if (cpwAlive(now)) {
        if (!cpwYielded) {
          if (g_out.shown)
            g_cpwGen++;  // our arrows had been shown: the widget takes the guidance instance back (its route start again)
          stampLog(g_out.shown ? "kombi: the widget draws the HUD: CarPlay arrows step aside (they had drawn: the widget takes it back)"
                               : "kombi: the widget draws the HUD: CarPlay arrows step aside");
          g_out.reset();
          g_out.c.closeFd();
          rg_file_unlink(marker);
          cpwYielded = true;
        }
        continue;
      }
      if (cpwYielded) {
        stampLog("kombi: the widget stopped: CarPlay arrows back");
        cpwYielded = false;
      }
    }
    if (g_out.frNeedsClear) {
      // Do not send a new graph before full cleanup of our partial graph.
      // Ownership was polled above; if observation is unavailable, fail closed.
      g_out.frNeedsClear = false;
      const bool alreadyTried = g_out.frSpent;
      g_out.frSpent = true;
      // A partial initial graph may already be visible: preserve our existing
      // watcher ownership marker until cancel is acknowledged.
      if (rg_file_write(marker, mine) != 0) {
        stampLog("FR-01: marker write failed; output stopped");
        g_out.c.closeFd();
        outputOff = true;
        continue;
      }
      if (!watching) { rg_watch_once(); watching = true; }
      if (slog.fd < 0) {
        stampLog("FR-01: BMW-route watch unavailable; no recovery packets sent");
        g_out.c.closeFd();
        outputOff = true;
        continue;
      }
      const bool ok = g_out.c.frCancelFull(g_out.g);
      g_out.reset();
      g_out.clearFailed = !ok;
      if (!ok) {
        stampLog("FR-01: full cancel FAILED; output stopped; marker retained");
        outputOff = true;
        continue;
      }
      rg_file_unlink(marker);
      if (alreadyTried) {
        stampLog("FR-01: retry budget exhausted; cleared; output stopped");
        outputOff = true;
        continue;
      }
      // Require a new valid distance update AFTER cleanup and a 5 s cooldown.
      rg_view fresh;
      g_out.frLastSeq = rg_view_get(&fresh) ? fresh.fr_update_seq : (got ? v.fr_update_seq : 0);
      g_out.frRetryAt = nowMs() + 5000;
      g_out.frWaiting = true;
      stampLog("FR-01: full cancel OK; waiting for fresh guidance and cooldown");
      continue;
    }
    if (g_out.frWaiting) {
      if (slog.fd < 0 || !active || v.rs != 1 || !v.known || (v.transition_pending && !v.transition_ready) ||
          !v.fr_update_seq || v.fr_update_seq == g_out.frLastSeq || !v.fr_update_ms ||
          now - v.fr_update_ms > 3000 || (!v.dist && !v.dist_s[0]) ||
          (int)(now - g_out.frRetryAt) < 0) continue;
      g_out.frWaiting = false;
      g_out.frRetrying = true;
      stampLog("FR-01: fresh guidance; one whole-graph recovery attempt");
    }
    if (kombi::gSeries() && rg_g30_value(CC_B3)) {
      // v1.9.03: preserve the bounded hold and late-send policy; do not clear on timeout.
      // Arrival, disabled HUD, reroute, BMW yield and ordinary ticks bypass this gate.
      int transition = got ? rg_transition_decide(&v, g_out.shown, g_out.lastIndex, g_out.lastEpoch) : RG_TRANS_PASS;
      if (rg_debug_log() && got && v.transition_pending && traceCount < rg_g30_value(CC_TRACE) &&
          (traceIdx != v.index || traceEpoch != v.lane_epoch || traceAction != transition)) {
        char message[200];
        snprintf(message, sizeof message, "B3-B3 TRACE mono_ms=%u idx=%u old_idx=%u age=%u ready=%u action=%d lanes=%u dist=%u shown=%u epoch=%u", now, v.index, g_out.lastIndex, v.transition_age, v.transition_ready, transition, v.nl, v.dist, (unsigned)g_out.shown, v.lane_epoch);
        stampLog(message);
        traceIdx = v.index; traceEpoch = v.lane_epoch; traceAction = transition; ++traceCount;
      }
      if (transition == RG_TRANS_LATE && lateIdx != v.index) {
        lateIdx = v.index;
        char m[120];
        snprintf(m, sizeof m, "B3-B3: v1.9.03 no proof for maneuver %u within %u ms: sent as it came (not cleared)", v.index, rg_g30_value(CC_HOLD));
        stampLog(m);
        g_out.lpResetProof();
      }
      if (transition == RG_TRANS_WAIT) { g_out.lpResetProof(); continue; }
      // A named new maneuver without its own data must not keep the previous lane row while waiting.
      if (got && g_out.shown && g_out.lastLanes.n && (!v.known || (within && !v.dist && !v.dist_s[0])) &&
          (v.index != g_out.lastIndex || v.lane_epoch != g_out.lastEpoch)) {
        g_out.clear();
        if (g_out.clearFailed) {
          stampLog("B3-B3: old maneuver cancel FAILED; stopping G-series output");
          outputOff = true;
          continue;
        }
        rg_file_unlink(marker);
        stampLog("LaneFix: cleared old maneuver while waiting for new data");
      }
    }
    if (!active) g_out.lpResetProof();
    if (!have && !within && got && v.hold && g_out.shown)
      continue;  // Loading / Locating between routes: keep the last arrow
    if (within) {
      if (!inGap && g_out.shown && rg_debug_log())
        logLine("kombi: guidance gap (route state %s%d): the arrow stays", "", (int)v.rs);
      inGap = true;
      if (!v.known || !g_out.shown || (!v.dist && !v.dist_s[0]))
        continue;  // nothing to update (or no distance: never a "0 m" from a no-route message): the KOMBI keeps what it shows
    } else {
      if (inGap && !active && g_out.shown)
        stampLog("kombi: guidance gap longer than 5 s: route ended");
      inGap = false;
    }
    if (active && !v.known) {  // the maneuver named before its data: wait a little rather than draw a straight arrow for it
      if (!waiting || waitIdx != v.index) {
        waiting = true;
        waitIdx = v.index;
        waitSince = now;
      }
      if (now - waitSince < (g_out.shown ? kUnknownHoldMs : kUnknownMs)) {
        g_out.lpResetProof();
        continue;
      }
    } else
      waiting = false;
    have = active || within;
    static kombi::Man m;
    if (have)
      kombi::manOf(v, m);
    else
      memset(&m, 0, sizeof m);
    bool was = g_out.shown;
    g_out.tick(have, m, now);
    if (!have && was)
      rg_kombi_invalidate_lanes();  // G series: the route ended (after the gap's grace); nothing on other cars
    if (g_out.shown && !was) {
      rg_file_write(marker, mine);
      if (!watching) {
        rg_watch_once();
        watching = true;
      }
    }
    if (!g_out.shown && was && !g_out.clearFailed)
      rg_file_unlink(marker);
    if (g_out.failed) {
      stampLog("kombi: output off for this session");
      outputOff = true;
    }
  }
  return 0;
}

}  // namespace

extern "C" void rgk_kick(void) {
  if (__atomic_exchange_n(&g_started, 1, __ATOMIC_ACQ_REL))
    return;
#ifdef KOMBI_HOST
  pthread_t t;
  if (pthread_create(&t, 0, worker, 0) != 0)
    stampLog("kombi: worker thread failed");
#else
  int t;
  if (pthread_create(&t, 0, worker, 0) != 0)
    stampLog("kombi: worker thread failed");
#endif
}
