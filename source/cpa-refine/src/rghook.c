/* rghook.c: CarPlay route guidance for the NBT Evo's iAP2 stack (QNX mm-ipod, "Media 1.0.70", 2017), which predates it.
   LD_PRELOAD into mm-ipod. Only read()/write() on the iAP2 transport descriptor are touched (found by its first iAP2 bytes,
   or $RGHOOK_DEV). The driver itself is not changed:

   outgoing  IdentificationInformation (0x1D01): adds 0x5200/0x5203 to MessagesSentByAccessory, 0x5201/0x5202/0x5204 to
             MessagesReceivedFromDevice and a RouteGuidanceDisplayComponent (param 30), then fixes lengths and checksums.
   inject    StartRouteGuidanceUpdates (0x5200) once IdentificationAccepted (0x1D02) arrives. The packet takes the next link
             sequence number; every later packet of the driver is renumbered (+delta) and every acknowledgement number the phone
             sends back is shifted (-delta), so both ends see a gap-free link.
   incoming  packets are buffered and handed to the driver whole (fields can be rewritten safely). RouteGuidanceUpdate (0x5201),
             RouteGuidanceManeuverUpdate (0x5202) and LaneGuidanceInformation (0x5204) are decoded: the current state goes to
             $RGHOOK_PPS (default /dev/shmem/carplaymenu-routeguidance, RG_PPS below; PPS-style "key::value" lines), every
             message to $RGHOOK_LOG.

   kombi     librghook-kombi.so only (built with RGHOOK_KOMBI, installed as librghook.so on cars with an Ethernet KOMBI: G-series,
             J29): the same guidance also goes to the KOMBI's route-guidance service, from a worker thread (rgkombi.cpp, kombi.h);
             rg_view_get() below hands it the state under st_lock. The plain librghook.so (MOST cars) has no network code.

   Parameter layout: same as the community implementation for VW/Audi MIB2 (github.com/WaylandAce/mib2q-carplay-rgi, rgd_tlv.h). */
#include "rgview.h"
typedef unsigned int u32;
typedef unsigned short u16;
typedef unsigned char u8;
typedef unsigned long size_t;
typedef int s32;
typedef short s16;
extern void *dlopen(const char *, int);
extern void *dlsym(void *, const char *);
extern int snprintf(char *, unsigned long, const char *, ...);
extern char *getenv(const char *);
extern void *memcpy(void *, const void *, unsigned long);
extern void *memset(void *, int, unsigned long);
extern void *memmove(void *, const void *, unsigned long);
extern int strcmp(const char *, const char *);
extern unsigned long strlen(const char *);
extern int sched_yield(void);
static void *libc(const char *n) {
  return dlsym(dlopen("libc.so.3", 2), n);
}
static long (*r_read)(int, void *, size_t);
static long (*r_write)(int, const void *, size_t);
static int (*r_open)(const char *, int, ...);
static int (*r_close)(int);
static int (*r_unlink)(const char *);

#define RG_COMP_ID 0x0F0E /* identifier of our RouteGuidanceDisplayComponent (unique among the head unit's components) */
/* The decoded guidance for hud.h (in the HMI, or here in mm-ipod): a file in RAM since 1.4.4. Until then it was /var/iap/pps/routeguidance
   on the flash disk, created, written and renamed by the iAP2 reader thread at every change (about once a second while guiding): a
   slow flash write held that thread, and with it the iPhone's whole iAP2 link, until it finished. The old file is removed at start. */
#define RG_PPS      "/dev/shmem/carplaymenu-routeguidance"
#define RG_PPS_OLD  "/var/iap/pps/routeguidance"
#define RG_PPS_SIZE 2048 /* the record: the text, then NULs (publish) */
#define SYN        0x80
#define ACK        0x40
static int transport_fd = -1, logfd = -2, ctl_sess = -1, inited, injected;
static u32 delta, last_out_seq, last_in_seq;
static volatile int lock_word;
/* Sleeps instead of spinning: mm-ipod's threads have different fixed priorities, and a higher one looping on sched_yield() never let
   the holder (the reader thread, writing StartRouteGuidanceUpdates under the lock) run again: mm-ipod at 100% CPU, link stalled. */
extern int usleep(unsigned);
static void lock(void) {
  while (__atomic_exchange_n(&lock_word, 1, __ATOMIC_ACQUIRE))
    usleep(1000);
}
static void unlock(void) {
  __atomic_store_n(&lock_word, 0, __ATOMIC_RELEASE);
}
/* the decoded state (st) between the reader thread (on_rg) and the KOMBI worker (rg_view_get) */
static volatile int st_word;
static void st_lock(void) {
  while (__atomic_exchange_n(&st_word, 1, __ATOMIC_ACQUIRE))
    usleep(1000);
}
static void st_unlock(void) {
  __atomic_store_n(&st_word, 0, __ATOMIC_RELEASE);
}
/* write() on the other fds goes to the next one in the chain, not straight to libc: librghook.so comes FIRST in LD_PRELOAD (the
   CarPlayMenu plugin's script, src/cpm.cpp), and a library preloaded after it may need to see those writes. QNX libc has no useful
   RTLD_NEXT: the next one is looked up in the LD_PRELOAD libraries after this one (dlsym on each one's handle). */
long write(int, const void *, size_t);
static void *next_sym(const char *n, void *self) {
  const char *e = getenv("LD_PRELOAD");
  char path[256];
  int seen = 0;
  while (e && *e) {
    unsigned k = 0;
    while (e[k] && e[k] != ':' && k + 1 < sizeof path) {
      path[k] = e[k];
      k++;
    }
    path[k] = 0;
    e += k;
    if (*e == ':')
      e++;
    if (!k)
      continue;
    if (!seen) {
      unsigned m = 0;
      while (path[m])
        m++;
      if (m >= 12 && !strcmp(path + m - 12, "librghook.so"))
        seen = 1;
      continue;
    }
    void *h = dlopen(path, 2);
    void *f = h ? dlsym(h, n) : 0;
    if (f && f != self)
      return f;
  }
  return libc(n);
}
/* ---- the menu's requests, read in mm-ipod ------------------------------------------------------------------------------------------
   The menu plugin runs in HmiMain3D, which may not be allowed to do what mm-ipod may (signal it, write the stick, install, reboot).
   This library is inside mm-ipod (with "CarPlay directions in HUD"): a thread here, started with the iAP2 link, looks at the menu's
   request file every 300 ms (usb_watch_step). 1.4.4-v1.5 it also took "Restart CarPlay" (RG_RESTART_REQ, "CPR1 <ms>": ended this
   mm-ipod); v1.6 (as bugfinderx 1.6.0) took that out with the button, gone since v1.5. The thread stays for the USB rows and
   "Restart head unit". Everything is looked up in libc at run time (nothing new is linked); without it (the computer's tests) there
   is no thread. */
struct rg_ts {
  long sec, nsec;
};
static int (*r_clock)(int, struct rg_ts *);
static u32 rg_now_ms(void) {
  struct rg_ts t = { 0, 0 };
  if (!r_clock || r_clock(2 /* CLOCK_MONOTONIC */, &t) != 0)
    return 0;
  return (u32)(t.sec * 1000 + t.nsec / 1000000);
}
/* v1.4: "Copy logs to USB" / "Install update from USB": the menu writes RG_USB_REQ, "USB1 <ms> copy|update", and this thread, which
   runs as mm-ipod (allowed to write the stick and to install, where the HMI may not be), starts usb.sh from the plugin folder in a
   process of its own (spawnl P_NOWAITO: it outlives this session) for a request under 10 s old, once (the request is removed first).
   The menu starts usb.sh itself when nothing here took it within 3 s (no CarPlay session). 1 = due; act gets "copy" or "update"
   (v1.5.02: or "reboot", the menu's "Restart head unit"; 1.4.7_Test: or "back"). */
#define RG_USB_REQ "/dev/shmem/carplaymenu-usbreq"
#define RG_USB_SH "/var/opt/hmi/data/rw/Plugins/CarPlayMenu/usb.sh"
int rg_usb_due(const char *c, u32 now, char *act, unsigned cap) {
  if (!c || c[0] != 'U' || c[1] != 'S' || c[2] != 'B' || c[3] != '1' || c[4] != ' ' || cap < 8)
    return 0;
  u32 ms = 0, nd = 0;
  const char *q = c + 5;
  for (; *q >= '0' && *q <= '9' && nd < 10; q++, nd++)
    ms = ms * 10 + (u32)(*q - '0');
  if (!nd || *q != ' ' || (int)(now - ms) < 0 || (int)(now - ms) >= 10000)
    return 0;
  q++;
  if (q[0] == 'c' && q[1] == 'o' && q[2] == 'p' && q[3] == 'y' && (q[4] == 0 || q[4] == '\n')) {
    act[0] = 'c', act[1] = 'o', act[2] = 'p', act[3] = 'y', act[4] = 0;
    return 1;
  }
  if (q[0] == 'u' && q[1] == 'p' && q[2] == 'd' && q[3] == 'a' && q[4] == 't' && q[5] == 'e' && (q[6] == 0 || q[6] == '\n')) {
    act[0] = 'u', act[1] = 'p', act[2] = 'd', act[3] = 'a', act[4] = 't', act[5] = 'e', act[6] = 0;
    return 1;
  }
  /* v1.5.02: "Restart head unit": usb.sh reboot (mm-ipod runs as root; the HMI's own sysmgr_reboot returned, 1.4.1) */
  if (q[0] == 'r' && q[1] == 'e' && q[2] == 'b' && q[3] == 'o' && q[4] == 'o' && q[5] == 't' && (q[6] == 0 || q[6] == '\n')) {
    act[0] = 'r', act[1] = 'e', act[2] = 'b', act[3] = 'o', act[4] = 'o', act[5] = 't', act[6] = 0;
    return 1;
  }
  /* CPA Refine 1.4.7_Test: the previous version installed again: usb.sh back */
  if (q[0] == 'b' && q[1] == 'a' && q[2] == 'c' && q[3] == 'k' && (q[4] == 0 || q[4] == '\n')) {
    act[0] = 'b', act[1] = 'a', act[2] = 'c', act[3] = 'k', act[4] = 0;
    return 1;
  }
  return 0;
}
static void log_text(const char *s);
int rg_file_read(const char *path, char *buf, unsigned cap);
int rg_lower_priority(int max);
static void usb_watch_step(void) {
  static int (*ul)(const char *);
  static int (*sp)(int, const char *, const char *, ...);
  char b[48], act[8];
  if (rg_file_read(RG_USB_REQ, b, sizeof b) <= 0 || !rg_usb_due(b, rg_now_ms(), act, sizeof act))
    return;
  if (!ul)
    ul = (int (*)(const char *))libc("unlink");
  if (!sp)
    sp = (int (*)(int, const char *, const char *, ...))libc("spawnle");
  if (!ul || ul(RG_USB_REQ) != 0)
    return;  // another reader took it
  /* v1.6.01 car log 2026-12-03: started with mm-ipod's environment, ksh loaded librghook (LD_PRELOAD) before usb.sh could unset it,
     and its init() removed the route guidance file (rg_clear): the HUD went blank until the iPhone's data changed (27 s parked).
     usb.sh now starts with mm-ipod's environment without LD_PRELOAD. */
  static char *envp[64];
  char ***envv = (char ***)libc("environ");
  unsigned ne = 0;
  for (char **e = envv ? *envv : 0; e && *e && ne + 1 < sizeof envp / sizeof envp[0]; e++) {
    const char *k = "LD_PRELOAD=";
    unsigned i = 0;
    while (k[i] && (*e)[i] == k[i])
      i++;
    if (k[i])
      envp[ne++] = *e;
  }
  envp[ne] = 0;
  char m[120];
  int pid = sp ? sp(3 /* P_NOWAITO */, "/bin/ksh", "ksh", RG_USB_SH, act, "mm-ipod", (char *)0, envp) : -1;
  snprintf(m, sizeof m, "usb: asked by the menu: usb.sh %s started (pid %d)\n", act, pid);
  log_text(m);
}
static void *restart_watch(void *a) {
  (void)a;
  rg_lower_priority(10);
  int (*sl)(unsigned) = (int (*)(unsigned))libc("usleep");
  if (!sl)
    return 0;
  for (;;) {
    sl(300000);
    usb_watch_step();  // v1.4
  }
  return 0;
}
static void restart_watch_once(void) {
  static volatile int done;
  if (__atomic_exchange_n(&done, 1, __ATOMIC_ACQ_REL))
    return;
  int (*pc)(int *, const void *, void *(*)(void *), void *) = (int (*)(int *, const void *, void *(*)(void *), void *))libc(
      "pthread_create");
  int t;
  if (!pc || !r_clock || pc(&t, 0, restart_watch, 0) != 0)
    log_text("usb: no watcher thread: the menu starts usb.sh itself\n");
}

static void rg_clear(void);
static void init(void) {
  if (inited)
    return;
  inited = 1;
  r_read = libc("read");
  r_write = next_sym("write", (void *)write);
  r_open = libc("open");
  r_close = libc("close");
  r_unlink = libc("unlink");
  r_clock = (int (*)(int, struct rg_ts *))libc("clock_gettime");
  rg_clear();
}
static volatile int log_opening;
/* v1.3: the free space where the log is, in bytes (0: not known). QNX's statvfs: f_bsize, f_frsize, then f_blocks, f_bfree and
   f_bavail as 32-bit low and high words. RGHOOK_FREE_KB gives it in tests. A value that does not look right counts as not known. */
static unsigned long log_free(const char *path) {
  const char *t = getenv("RGHOOK_FREE_KB");
  if (t) {
    unsigned long v = 0;
    while (*t >= '0' && *t <= '9')
      v = v * 10 + (unsigned long)(*t++ - '0');
    return v << 10;
  }
  int (*sv)(const char *, void *) = (int (*)(const char *, void *))libc("statvfs");
  static unsigned int w[64];
  if (!sv || sv(path, w))
    return 0;
  unsigned long fr = w[1] ? w[1] : w[0];
  unsigned int sh = 9;  /* no division (the car's libc has no __aeabi_uidiv): the block size as a power of two */
  while (sh < 16 && (1ul << sh) < fr)
    sh++;
  if ((1ul << sh) != fr || w[7] || w[6] > w[2])
    return 0;
  if (w[6] > (0x7fffffffu >> sh))
    return 0x7fffffffu;
  return (unsigned long)w[6] << sh;
}
static void log_text(const char *s) {
  if (logfd == -2) { /* opened (and truncated) once: the KOMBI / MOST worker may log first, with the route guidance thread */
    while (__atomic_exchange_n(&log_opening, 1, __ATOMIC_ACQUIRE))
      usleep(1000);
    if (logfd == -2) {
      const char *p = getenv("RGHOOK_LOG");
      const char *lp = p ? p : "/var/iap/rghook.log";
      /* personal v0.9: the last session's log is kept as rghook.log.1 (a new CarPlay session starts a new mm-ipod, which used to
         wipe the log of the drive before it); v1.1: the one before as rghook.log.2; v1.5.03: up to .4 (wireless CarPlay may connect
         twice at a start, which pushed the drive before out) */
      int (*rn)(const char *, const char *) = (int (*)(const char *, const char *))libc("rename");
      char a[160], b[160];
      /* CPA Refine 1.4.7_Test: wireless CarPlay's first (Bluetooth) session leaves a log of about 2.5 KB at every start; with five kept,
         the drive of 2026-12-25 10:51 was pushed out within three hours. A log under 4 KB is written over, not kept. */
      static u8 small[4096];
      long had = 0;
      int of = r_open(lp, 0, 0);
      if (of >= 0) {
        for (long k; had < (long)sizeof small && (k = r_read(of, small, sizeof small - (unsigned long)had)) > 0;)
          had += k;
        r_close(of);
      }
      if (rn && had >= (long)sizeof small && strlen(lp) < sizeof a - 4) {
        for (int k = 3; k >= 0; k--) {
          if (k)
            snprintf(a, sizeof a, "%s.%d", lp, k);
          else
            snprintf(a, sizeof a, "%s", lp);
          snprintf(b, sizeof b, "%s.%d", lp, k + 1);
          rn(a, b);
        }
      }
      logfd = r_open(lp, 0x301, 0644);
    }
    __atomic_store_n(&log_opening, 0, __ATOMIC_RELEASE);
  }
  /* v1.1: at most log_max bytes a session (switch hud_log_mb, 1..200 MB, default 20): three logs are kept now, and the lines carry
     every byte, so a long drive must not fill /var/iap */
  static unsigned long log_bytes, log_max;
  if (!log_max) {
    log_max = 20ul << 20;
    const char *cfg = getenv("RGHOOK_CFG");
    char fp[200];
    snprintf(fp, sizeof fp, "%s/hud_log_mb", cfg ? cfg : "/var/opt/hmi/data/rw/carplaymenu");
    int fd = r_open(fp, 0, 0);
    if (fd >= 0) {
      char nb[12] = {0};
      long k = r_read(fd, nb, sizeof nb - 1);
      r_close(fd);
      unsigned long v = 0;
      for (long i = 0; i < k && nb[i] >= '0' && nb[i] <= '9'; i++)
        v = v * 10 + (unsigned long)(nb[i] - '0');
      if (v >= 1 && v <= 200)
        log_max = v << 20;
    }
    /* v1.3: and at most half the free space there (other cars may have less room in /var/iap): the rest stays free */
    const char *lp = getenv("RGHOOK_LOG");
    unsigned long fr = logfd >= 0 ? log_free(lp ? lp : "/var/iap/rghook.log") : 0;
    if (fr && log_max > fr / 2) {
      log_max = fr / 2 > 4096 ? fr / 2 : 4096;
      char m[140];
      int k = snprintf(m, sizeof m, "rghook: v1.3: log limited to %lu KB this session (half the %lu KB free)\n", log_max >> 10,
                       fr >> 10);
      if (k > 0 && k < (int)sizeof m)
        r_write(logfd, m, (unsigned long)k);
    }
  }
  if (logfd >= 0 && log_bytes < log_max) {
    unsigned long n = strlen(s);
    log_bytes += n;
    if (log_bytes >= log_max) {
      static const char full[] = "rghook: log full (hud_log_mb): nothing more this session\n";
      r_write(logfd, full, sizeof full - 1);
    } else
      r_write(logfd, s, n);
  }
}
/* A switch file in the plugin's settings folder ($RGHOOK_CFG in tests; /var may not be linked yet when mm-ipod starts): 1 = present. */
static int cfg_switch(const char *name) {
  init();
  const char *cfg = getenv("RGHOOK_CFG");
  for (int i = 0; i < 3; i++) {
    const char *d = i == 0 ? cfg : i == 1 ? "/var/opt/hmi/data/rw/carplaymenu" : "/fs/sda1/opt/hmi/data/ID5/carplaymenu";
    if (!d || !*d)
      continue;
    char p[192];
    snprintf(p, sizeof p, "%s/%s", d, name);
    int fd = r_open(p, 0);
    if (fd >= 0) {
      r_close(fd);
      return 1;
    }
  }
  return 0;
}
#ifdef G30_CC
/* Read one bounded, versioned profile exactly once per mm-ipod process. No live changes. */
static unsigned cc_values[CC_COUNT];
static int cc_state, cc_valid;
static int cc_parse(const char *s, unsigned *v) {
  static const unsigned lo[CC_COUNT]={1,1,100,100,100,1,0,0,100,100,1,0,0,0};
  static const unsigned hi[CC_COUNT]={100,100,2000,2000,5000,5000,60000,5000,100000,100000,10000,1,1,2};
  const char *magic="G30CC1 ";
  while (*magic) if (*s++ != *magic++) return 0;
  for (unsigned i=0;i<CC_COUNT;i++) {
    unsigned n=0,d=0;
    while (*s>='0'&&*s<='9') { if (++d>6) return 0; n=n*10+(unsigned)(*s++-'0'); }
    if (!d || n<lo[i] || n>hi[i] || (i==CC_WITHIN && n && n<100)) return 0;
    v[i]=n;
    if (i+1<CC_COUNT && *s++!=' ') return 0;
  }
  if (*s=='\n') ++s;
  return !*s;
}
static void cc_load(void) {
  if (__atomic_load_n(&cc_state,__ATOMIC_ACQUIRE)==2) return;
  int expected=0;
  if (__atomic_compare_exchange_n(&cc_state,&expected,1,0,__ATOMIC_ACQ_REL,__ATOMIC_ACQUIRE)) {
    char p[192], b[256];
    const char *cfg=getenv("RGHOOK_CFG");
    snprintf(p,sizeof p,"%s/g30_cc_profile",cfg?cfg:"/var/opt/hmi/data/rw/carplaymenu");
    int n=rg_file_read(p,b,sizeof b);
    cc_valid=n>0 && n<(int)sizeof(b)-1 && cc_parse(b,cc_values);
    if (!cc_valid) for(unsigned i=0;i<CC_COUNT;i++) cc_values[i]=cc_default[i];
    __atomic_store_n(&cc_state,2,__ATOMIC_RELEASE);
  } else while(__atomic_load_n(&cc_state,__ATOMIC_ACQUIRE)!=2) usleep(1000);
}
unsigned rg_g30_value(unsigned i) { cc_load(); return i<CC_COUNT?cc_values[i]:0; }
int rg_g30_profile_valid(void) { cc_load(); return cc_valid; }
#endif

/* Switch debug_log: the per-message lines (every route guidance message, the lanes, the control message ids) only with it. Read once. */
int rg_debug_log(void) {
#ifdef G30_CC
  if (rg_g_series() && rg_g30_value(CC_DEBUG)!=2) return (int)rg_g30_value(CC_DEBUG);
#endif
  /* CPA Refine 1.1.0: the menu's "CarPlay log collection" applies at once: the switch is read again every 5 s (was once a session) */
  static volatile int on = -1;
  static volatile u32 at;
  u32 now = rg_now_ms();
  if (on < 0 || !now || now - at >= 5000) {
    on = cfg_switch("debug_log");
    at = now;
  }
  return on;
}
/* v1.9.01: switch kombi_g, written by the menu's car type "BMW G series (Ethernet cluster)" (cpm.cpp setCar): the G30 owner's lane
   and position changes for the Ethernet KOMBI (kombi.h gSeries, rgkombi.cpp, kl above). Read once (mm-ipod lives one CarPlay session). */
int rg_g_series(void) {
  return 1; /* CPA Refine: BMW G series (Ethernet KOMBI) only, always on (the car type menu is gone) */
}
/* Test switch keep_start_marker: the start marker (type 11) stays shown even when the iPhone already lists the first turn after it
   (cur_view). Read once. */
static int keep_start_marker(void) {
  static volatile int on = -1;
  if (on < 0)
    on = cfg_switch("keep_start_marker");
  return on;
}
static u8 checksum(const u8 *b, u32 n) {
  u32 s = 0;
  while (n--)
    s += *b++;
  return (u8)(0x100 - (s & 0xff));
}
static u16 be16(const u8 *p) {
  return (u16)(p[0] << 8 | p[1]);
}
static void wbe16(u8 *p, u32 v) {
  p[0] = (u8)(v >> 8);
  p[1] = (u8)v;
}

/* ---------------- identification patch ---------------- */
static u32 tlv(u8 *o, u32 id, const void *d, u32 n) {
  wbe16(o, 4 + n);
  wbe16(o + 2, id);
  if (n)
    memcpy(o + 4, d, n);
  return 4 + n;
}
static u32 tlv16(u8 *o, u32 id, u32 v) {
  u8 b[2];
  wbe16(b, v);
  return tlv(o, id, b, 2);
}
static u32 rg_component(u8 *o) {
  u8 in[256];
  u32 k = 0;
  static const char nm[] = "Head-Up Display";
  k += tlv16(in + k, 0, RG_COMP_ID);
  k += tlv(in + k, 1, nm, sizeof nm); /* identifier, name (UTF-8, NUL-terminated) */
  k += tlv16(in + k, 2, 0x100);
  k += tlv16(in + k, 3, 0x100);
  k += tlv16(in + k, 4, 0x100);
  k += tlv16(in + k, 5, 0x100); /* max road/destination/after-road/description lengths */
  k += tlv16(in + k, 6, 6);     /* max guidance maneuver storage */
  k += tlv16(in + k, 7, 0x100);
  k += tlv16(in + k, 8, 6); /* lane guidance description length, storage */
  return tlv(o, 30, in, k);
}
/* msg = control message (40 40 len id params); returns new length (written to out) */
static u32 patch_ident(const u8 *msg, u32 n, u8 *out) {
  u32 o = 6, i = 6, have = 0;
  memcpy(out, msg, 6);
  while (i + 4 <= n) {
    u32 ln = be16(msg + i), id = be16(msg + i + 2);
    if (ln < 4 || i + ln > n)
      break;
    if (id == 30)
      have = 1;
    if (id == 6 || id == 7) {
      static const u16 snd[] = { 0x5200, 0x5203 }, rcv[] = { 0x5201, 0x5202, 0x5204 };
      const u16 *a = id == 6 ? snd : rcv;
      u32 na = id == 6 ? 2 : 3;
      memcpy(out + o, msg + i, ln);
      u32 add = 0;
      for (u32 j = 0; j < na; j++) {
        u32 dup = 0;
        for (u32 q = 4; q + 1 < ln; q += 2)
          if (be16(msg + i + q) == a[j])
            dup = 1;
        if (!dup) {
          wbe16(out + o + ln + add, a[j]);
          add += 2;
        }
      }
      wbe16(out + o, ln + add);
      o += ln + add;
    } else {
      memcpy(out + o, msg + i, ln);
      o += ln;
    }
    i += ln;
  }
  if (!have)
    o += rg_component(out + o);
  wbe16(out + 2, o);
  return o;
}

/* ---------------- route guidance decode ---------------- */
/* iOS sends the maneuvers (0x5202) and the lane sets (0x5204) of the whole route, each index once (CarPlay keeps what it has sent
   and does not send it again: mib2q-carplay-rgi, rgd_tlv.h / rgd_hook.c), in increasing order and long before they are needed. They
   are kept by their index (1.3.1). Before, they went into index % 32 / % 8 slots: on a longer route a later index took the slot of
   the current one, so the arrow came from another maneuver, and a lane set that came again took its slot back from the later one:
   the lane row went on and off. A new index takes a free slot, else the one needed least (key_slot). */
#define RG_MANS     128
#define RG_LANESETS 48
struct rgs_man {
  u32 used, idx, type, dist, side, jtype, nang;
  u32 lp_gen; /* LP-08: typed maneuver received in the evidence generation */
  s32 exit_angle;
  u32 angle_src; /* exit_angle: 0 the iPhone's (field 11), 1 the description's clock direction, 2 the exit number on the junction */
  s16 ang[8];
  char road[128], desc[128], exit[16];
};
struct rgs_lanes {
  u32 used, idx, n;
  u32 lp_gen; /* LP-08: provenance for optimization only */
  struct {
    u32 pos, status, na;
    s32 hl;
    s16 ang[4];
  } l[8];
};
static struct {
  u32 route_state, maneuver_state, dist, dist_units, rem, rem_units, eta, cur_idx, has_cur, next_idx, has_next;
  u32 ic_third, ic_list3; /* IC-01: exact three-entry maneuver list */
  u32 load_ms; /* v1.8.03: when the route state last went to 3 (Loading) in this session (rg_now_ms, never 0); 0 = not yet */
  char road[128], dest[128], dist_s[32], rem_s[32], src[64];
  struct rgs_man man[RG_MANS];
  /* lane guidance: RouteGuidanceUpdate 16 LaneGuidanceIndex, 18 LaneGuidanceShowing; LaneGuidanceInformation (0x5204) sets, by index */
  u32 lane_idx, has_lane_idx, lane_show, has_lane_show;
  struct rgs_lanes lanes[RG_LANESETS];
} st;
#ifdef RGHOOK_KOMBI
/* v1.9.01, menu car type "BMW G series" only (rg_g_series; from a BMW G30 owner's work on CPA_own v1.7, TMAP; "LaneFix"):
   never re-use an old lane reference across a maneuver / route boundary. A reference can come before its new set; the same old
   index needs a fresh set, and an omitted reference needs a new explicit one. The publish() file (MOST) keeps lanes_shown (1.5.5);
   the KOMBI's rg_view_get takes these rules instead, and kombi.h keeps the last row shown (steadyLanes). B3-B3 adds a bounded
   old-display hold and an evidence gate for the G series. */
static struct { u32 epoch, need_ref, blocked, blocked_idx, ic_alias_valid, ic_alias_index;
  u32 lp_rx_ms, lp_rx_idx, lp_rx_cur, lp_ref_ms, lp_ref_idx, lp_ref_cur;
  u32 lp_pending, lp_target, lp_target_ref;
  u32 fr_update_seq, fr_update_ms;
  u32 pre_ms, pre_from, pre_cur; /* v2.0: a lane reference changed under the same maneuver (Naver: just before the maneuver) */
  u32 kk_ms, kk_idx, kk_cur;      /* CPA Refine 1.1.0: a lane set or "showing" on for the same reference just before (KakaoNavi) */
  u32 r0_ms;                      /* CPA Refine 1.1.0: when the route state went to 0 / 2 (a route ended), for a new route's start */
} kl;
/* LP-08: independent conservative evidence generation. Never changes baseline lane cache. */
static u32 lp_gen = 1, lp_ref_valid, lp_ref_idx, lp_ref_cur, lp_dist_valid;
static void lp_boundary(void) {
  if (!++lp_gen) ++lp_gen;
  lp_ref_valid = lp_dist_valid = 0;
}
/* HW-01 prototype: independent, G30/TMAP-only exit row, not a distance gate. */
static struct { u32 phase, cur, ref, started, least, gen; struct rgs_lanes row; } hw;
static void hw_clear(void) { memset(&hw,0,sizeof hw); }
static struct { u32 pending, idx, started, old_dist, dist_evidence, off_evidence; } bt;
static void kl_boundary(u32 had_lane, u32 lane_idx, int route) {
  kl.ic_alias_valid = 0;
  kl.fr_update_ms = 0;
  kl.lp_rx_ms = kl.lp_ref_ms = kl.lp_pending = 0;
  if (route) {
    hw_clear();
    lp_boundary();
    memset(&bt, 0, sizeof bt);
    ++kl.epoch;
    /* Old route indices can be reused. Fail closed rather than display a cached old row. */
    memset(st.lanes, 0, sizeof st.lanes);
  }
  kl.need_ref = 1;
  kl.blocked = had_lane;
  kl.blocked_idx = lane_idx;
}
void rg_kombi_invalidate_lanes(void) {
  if (!rg_g_series())
    return;
  st_lock();
  kl_boundary(st.has_lane_idx, st.lane_idx, 1);
  st_unlock();
}
#else
void rg_kombi_invalidate_lanes(void) {}
#endif
static const struct rgs_man no_man; /* a maneuver not received (all zero) */
struct rgs_key {
  u32 used, idx;
};
#define KEY_AT(base, size, i) ((struct rgs_key *)((u8 *)(base) + (size) * (i)))
static int key_find(void *base, u32 n, u32 size, u32 idx) {
  for (u32 i = 0; i < n; i++)
    if (KEY_AT(base, size, i)->used && KEY_AT(base, size, i)->idx == idx)
      return (int)i;
  return -1;
}
/* The slot for index idx: its own, a free one, else one already passed (the lowest index below the current one: iOS counts on, and
   a new route sends its own again), else the farthest ahead if idx is nearer than it. -1 = not kept (idx is farther than all, or
   behind the current one). The current index and the one after it are never taken. */
static int key_slot(void *base, u32 n, u32 size, u32 idx, int has_cur, u32 cur, int has_next, u32 next) {
  int f = key_find(base, n, size, idx), passed = -1, ahead = -1;
  if (f >= 0)
    return f;
  for (u32 i = 0; i < n; i++) {
    const struct rgs_key *k = KEY_AT(base, size, i);
    if (!k->used)
      return (int)i;
    if ((has_cur && k->idx == cur) || (has_next && k->idx == next))
      continue;
    if (has_cur && k->idx < cur) {
      if (passed < 0 || k->idx < KEY_AT(base, size, passed)->idx)
        passed = (int)i;
    } else if (ahead < 0 || k->idx > KEY_AT(base, size, ahead)->idx)
      ahead = (int)i;
  }
  if (passed >= 0)
    return passed;
  if (has_cur && idx < cur)
    return -1; /* behind the current one */
  return ahead >= 0 && idx < KEY_AT(base, size, ahead)->idx ? ahead : -1;
}
static const struct rgs_man *man_get(u32 idx) {
  int i = key_find(st.man, RG_MANS, sizeof st.man[0], idx);
  return i >= 0 ? &st.man[i] : &no_man;
}
static const struct rgs_lanes *lanes_get(u32 idx) {
  int i = key_find(st.lanes, RG_LANESETS, sizeof st.lanes[0], idx);
  return i >= 0 ? &st.lanes[i] : 0;
}
#ifdef RGHOOK_KOMBI
/* IC-01: a renumbered list is not necessarily a different maneuver.
   Narrow exception: identical three named maneuver records, explicit unchanged
   destination, distances and visible lane reference, well before the turn.
   Do not infer equivalence from a road name or lane index alone. */
static int ic_same_man(u32 a, u32 b) {
  const struct rgs_man *x = man_get(a), *y = man_get(b);
  if (!x->used || !y->used || !x->road[0] || !x->dist ||
      x->type != y->type || x->dist != y->dist || x->side != y->side ||
      x->jtype != y->jtype || x->nang != y->nang || x->exit_angle != y->exit_angle ||
      x->angle_src != y->angle_src || strcmp(x->road,y->road) ||
      strcmp(x->desc,y->desc) || strcmp(x->exit,y->exit)) return 0;
  for (u32 j=0; j<x->nang; ++j) if (x->ang[j]!=y->ang[j]) return 0;
  return 1;
}
#endif
#ifdef RGHOOK_KOMBI
/* Narrow observed classifier; unknown road types keep IC-03 behavior. */
static int hw_exit(const struct rgs_man *m) {
  if (!m->used || !(m->type == 23 || m->type == 22 || (m->type >= 49 && m->type <= 53))) return 0;
  for (u32 i=0; m->road[i] && i+2<sizeof m->road; ++i)
    if ((m->road[i]=='I' || m->road[i]=='J') && m->road[i+1]=='C' &&
        (!m->road[i+2] || m->road[i+2]==' ' || m->road[i+2]=='/')) return 1;
  return 0;
}
/* A retransmission is not a new lane selection. Preserve already proved
   identity only when every decoded lane attribute and route generation agree. */
static int hw_same_row(const struct rgs_lanes *a, const struct rgs_lanes *b) {
  if (!a || !b || !a->used || !b->used || a->idx!=b->idx ||
      a->lp_gen!=b->lp_gen || a->n!=b->n || a->n>8) return 0;
  for (u32 i=0;i<a->n;++i) {
    if (a->l[i].pos!=b->l[i].pos || a->l[i].status!=b->l[i].status ||
        a->l[i].hl!=b->l[i].hl || a->l[i].na!=b->l[i].na || a->l[i].na>4) return 0;
    for (u32 j=0;j<a->l[i].na;++j) if (a->l[i].ang[j]!=b->l[i].ang[j]) return 0;
  }
  return 1;
}
static int hw_row_valid(const struct rgs_lanes *r) {
  if (!r || !r->n || r->n>8) return 0;
  int recommended=0;
  for(u32 i=0;i<r->n;++i) {
    if (r->l[i].status>2 || (i && r->l[i].pos<=r->l[i-1].pos) ||
        (!r->l[i].na && r->l[i].hl==1000)) return 0;
    if(r->l[i].status) recommended=1;
  }
  return recommended;
}
#endif
static void cpstr(char *d, u32 cap, const u8 *s, u32 n) {
  u32 k = 0;
  while (k < n && k + 1 < cap && s[k]) {
    d[k] = (char)s[k];
    k++;
  }
  d[k] = 0;
}
static u32 uint_be(const u8 *p, u32 n) {
  u32 v = 0;
  for (u32 i = 0; i < n && i < 4; i++)
    v = v << 8 | p[n > 4 ? n - 4 + i : i];
  return v;
} /* BE, low 32 bits */
/* The distance in the iPhone's units, from metres (for a maneuver the iPhone sent no distance text for yet; cur_view). Units: 0 km,
   1 mi, 2 m, 3 yd, 4 ft. Integer only (no soft-float in the car's libc): one decimal for km and mi. */
static __attribute__((noinline)) u32 round10(u32 x) { return (x + 5) / 10 * 10; }
static __attribute__((noinline)) u32 round50(u32 x) { return (x + 25) / 50 * 50; }
static void fmt_dist(char *o, u32 cap, u32 m, u32 units) {
  if (units == 1 || units == 3 || units == 4) {
    u32 ft = (m * 3281 + 500) / 1000, yd = (m * 1094 + 500) / 1000;
    if (units == 3 && yd < 500)
      snprintf(o, cap, "%u yd", yd < 100 ? round10(yd) : round50(yd));
    else if (units != 3 && ft < 1000)
      snprintf(o, cap, "%u ft", ft < 100 ? round10(ft) : round50(ft));
    else {
      u32 t = (m * 10 + 804) / 1609; /* tenths of a mile, rounded */
      snprintf(o, cap, "%u.%u mi", t / 10, t % 10);
    }
  } else if (m < 1000)
    snprintf(o, cap, "%u m", m < 100 ? round10(m) : round50(m));
  else {
    u32 t = (m + 50) / 100;
    snprintf(o, cap, "%u.%u km", t / 10, t % 10);
  }
}
/* The maneuver to show and its distance (issue #9, F25 X3: "the first direction after a reroute feels missed"). After a reroute the
   iPhone's current list (0x5201 field 13) is [0, 1]: the start marker (type 11, 0 m) and the first real turn; it moves on to [1, 2]
   only later, so the HUD showed the start marker, sometimes twice, instead of the turn. When the current maneuver is the start
   marker, the car is at it (30 m or less) and the iPhone already lists, and has sent, the next one, that one is shown: with its step
   length (0x5202 field 5, from the start marker to it) as the distance, in the iPhone's units, or with the iPhone's own distance when
   the step length is unknown. Test switch keep_start_marker: the start marker as before. Called under st_lock (or from on_rg). */
static u32 cur_view(u32 *dist, char *ds, u32 cap) {
  const struct rgs_man *C = man_get(st.cur_idx), *N = man_get(st.next_idx);
  *dist = st.dist;
  snprintf(ds, cap, "%s", st.dist_s);
  /* CPA Refine 1.1.0 (KakaoNavi, 2026-12-16 08:22 KST: right, straight, right within a second after a reroute): Kakao gives the
     start marker the distance to the first real turn (248 m, that turn's own step length) instead of 0, so the 30 m rule stopped
     skipping it and the marker showed as a straight arrow. A distance within 30 m of the next maneuver's step length is that turn's. */
  int near_next = N->used && N->dist && (st.dist > N->dist ? st.dist - N->dist : N->dist - st.dist) <= 30;
  if (!st.has_next || st.next_idx == st.cur_idx || !C->used || C->type != 11 || (st.dist > 30 && !near_next) || !N->used ||
      N->type == 11 || keep_start_marker())
    return st.cur_idx;
  u32 m = N->dist;
  if (m) {
    *dist = m;
    fmt_dist(ds, cap, m, st.dist_units);
  }
  static u32 logged = 0xffffffff;
  if (rg_debug_log() && logged != (st.cur_idx << 16 | st.next_idx)) {
    logged = st.cur_idx << 16 | st.next_idx;
    char b[120];
    snprintf(b, sizeof b, "RG start marker %u at %u m: showing maneuver %u (type %u, %u m)\n", st.cur_idx, st.dist, st.next_idx,
             N->type, *dist);
    log_text(b);
  }
  return st.next_idx;
}
/* 1.5.5 (ghackt/Carplay-advanced-installer issue #49: BMW G30, Ethernet KOMBI with the HUD, Naver Map): some apps send a
   junction's lanes once and empty ones on the updates after it (LaneGuidanceShowing off, a lane index with an empty set or none, or
   the set again without lanes), so the lane row went after a second (the KOMBI keeps a row that goes 2.5 s, kLaneGapMs). Now the
   last lanes shown for a maneuver stay while the iPhone shows none and:
     * it is still the same maneuver: index, type, step length and road (a reroute numbers its maneuvers again from the start);
     * the distance to it has not grown more than LANE_HOLD_BACK past the least seen (driving away: passed or missed);
     * the route has not arrived (state 2) and a maneuver is current.
   Lanes from the iPhone always replace them. The MOST HUD (publish) and the KOMBI (rg_view_get) get the same lanes. Switch
   lanes_no_hold: as before (the iPhone's lanes only). Under the state lock, as both callers are.
   v1.9.17 (a 6WA owner's log, 2026-12-13, Naver Map): on a long step (9.8 km on, 1.3 km on) Naver showed a junction's lanes on the
   way and then none, and they were held till the step's end, kilometres after that junction. Now they are held only when they go
   within LANE_HOLD_NEAR of the maneuver (issue #49's case: they went a few metres before it); farther away the hold ends. */
#define LANE_HOLD_BACK 50
#define LANE_HOLD_NEAR 300
static struct {
  u32 on, logged, idx, type, step, road, least;
  struct rgs_lanes set;
} hold;
static u32 road_sum(const char *s) { /* FNV-1a: the maneuver's road, to tell a reroute's maneuver with the same index */
  u32 h = 2166136261u;
  for (; *s; s++)
    h = (h ^ (u8)*s) * 16777619u;
  return h;
}
static int lanes_no_hold(void) { /* read once */
  static volatile int on = -1;
  if (on < 0)
    on = cfg_switch("lanes_no_hold");
  return on;
}
/* the lanes to show with maneuver cur (as cur_view gives it) at dist metres: the iPhone's, else the held ones, else none */
static const struct rgs_lanes *lanes_shown(u32 cur, u32 dist) {
  const struct rgs_lanes *S = 0;
  if (st.has_lane_idx && (!st.has_lane_show || st.lane_show)) {
    S = lanes_get(st.lane_idx);
    if (S && !S->n)
      S = 0;
  }
  if (!st.has_cur) {
    hold.on = 0;
    return S;
  }
  const struct rgs_man *M = man_get(cur);
  u32 road = road_sum(M->road);
  if (S) {
    hold.on = 1;
    hold.logged = 0;
    hold.idx = cur;
    hold.type = M->type;
    hold.step = M->dist;
    hold.road = road;
    hold.least = dist;
    memcpy(&hold.set, S, sizeof hold.set);
    return S;
  }
  if (!hold.on || lanes_no_hold())
    return 0;
  const char *why = 0;
  if (st.route_state == 2)
    why = "arrived";
  else if (cur != hold.idx || M->type != hold.type || M->dist != hold.step || road != hold.road)
    why = "another maneuver";
  else if (dist > hold.least + LANE_HOLD_BACK)
    why = "driving away";
  else if (dist > LANE_HOLD_NEAR)
    why = "far from the maneuver";
  if (why) {
    hold.on = 0;
    if (rg_debug_log()) {
      char b[96];
      snprintf(b, sizeof b, "RG lanes held for maneuver %u: ended (%s, %u m)\n", hold.idx, why, dist);
      log_text(b);
    }
    return 0;
  }
  if (dist < hold.least)
    hold.least = dist;
  if (!hold.logged && rg_debug_log()) {
    hold.logged = 1;
    char b[96];
    snprintf(b, sizeof b, "RG lanes held for maneuver %u at %u m (the iPhone shows none)\n", cur, dist);
    log_text(b);
  }
  return &hold.set;
}
static void publish(void) {
  const char *p = getenv("RGHOOK_PPS");
  char b[RG_PPS_SIZE];
  if (!p)
    p = RG_PPS;
  u32 cur = st.cur_idx, dist = st.dist;
  char ds[32];
  if (st.has_cur)
    cur = cur_view(&dist, ds, sizeof ds);
  else
    snprintf(ds, sizeof ds, "%s", st.dist_s);
  int k =
      snprintf(b, sizeof b,
               "@routeguidance\nroute_state:n:%u\nmaneuver_state:n:%u\ndist_to_maneuver:n:%u\ndist_to_maneuver_units:n:%u\n"
               "dist_to_maneuver_string::%s\ndistance_remaining:n:%u\ndistance_remaining_string::%s\ncurrent_road::%s\ndestination:"
               ":%s\nsource::%s\n",
               st.route_state, st.maneuver_state, dist, st.dist_units, ds, st.rem, st.rem_s, st.road, st.dest, st.src);
  /* v1.8.02 (CPA_own): the arrival time (0x5201 field 5, seconds since 1970, UTC; its low 32 bits) and the remaining distance's units
     (field 9: 0 km, 1 mi, 2 m, 3 yd, 4 ft), for hud.h's time left and the screen before the first turn */
  if (k > 0 && k < (int)sizeof b)
    k += snprintf(b + k, sizeof b - k, "eta:n:%u\ndistance_remaining_units:n:%u\n", st.eta, st.rem_units);
  /* v1.8.03 (CPA_own): when this session last saw route state 3 (Loading): hud.h shows its departure screen only for a route that
     was loaded in this session (not for one already running when CarPlay connects again) */
  if (k > 0 && k < (int)sizeof b)
    k += snprintf(b + k, sizeof b - k, "route_load_ms:n:%u\n", st.load_ms);
  if (st.has_cur) {
    const struct rgs_man *M = man_get(cur);
    /* maneuver_step_length: the maneuver's step length (0x5202 field 5, metres), the HUD effects' range (hud.h) */
    k += snprintf(b + k, sizeof b - k,
                  "maneuver_index:n:%u\nmaneuver_type:n:%u\nmaneuver_exit_angle:n:%d\nmaneuver_driving_side:n:%u\nmaneuver_road::%"
                  "s\nmaneuver_description::%s\nmaneuver_step_length:n:%u\n",
                  cur, M->type, M->exit_angle, M->side, M->road, M->desc, M->dist);
    /* JunctionType (0 intersection, 1 roundabout) and the angles of the junction's roads, for the side roads on the HUD (hudshapes.h) */
    if (M->angle_src) /* not the iPhone's own: where it came from (for the logs; hud.h does not read it) */
      k += snprintf(b + k, sizeof b - k, "maneuver_exit_angle_from::%s\n", M->angle_src == 1 ? "description" : "exit_number");
    k += snprintf(b + k, sizeof b - k, "maneuver_junction_type:n:%u\nmaneuver_junction_angles::", M->jtype);
    for (u32 q = 0; q < M->nang && k < (int)sizeof b - 16; q++)
      k += snprintf(b + k, sizeof b - k, q ? ",%d" : "%d", (int)M->ang[q]);
    k += snprintf(b + k, sizeof b - k, "\n");
  }
  /* The lanes the iPhone shows now, left to right: "status/highlight/angle,angle;..." (status 0 not good, 1 good, 2 preferred;
     highlight 1000 = none; angles as the exit angle, 0 straight on, positive to the right). Only while it shows them, or (1.5.5)
     while they are held for the same maneuver (lanes_shown). */
  if (st.has_lane_idx) {
    k += snprintf(b + k, sizeof b - k, "lane_guidance_index:n:%u\nlane_guidance_showing:n:%u\n", st.lane_idx,
                  st.has_lane_show ? st.lane_show : 1);
    const struct rgs_lanes *S = lanes_shown(cur, dist);
    if (S) {
      k += snprintf(b + k, sizeof b - k, "lanes::");
      for (u32 q = 0; q < S->n && k < (int)sizeof b - 48; q++) {
        const __typeof__(st.lanes[0].l[0]) *L = &S->l[q];
        k += snprintf(b + k, sizeof b - k, "%s%u/%d/", q ? ";" : "", L->status, (int)L->hl);
        for (u32 a = 0; a < L->na; a++)
          k += snprintf(b + k, sizeof b - k, a ? ",%d" : "%d", (int)L->ang[a]);
      }
      k += snprintf(b + k, sizeof b - k, "\n");
    }
  }
  /* 1.5.4 (ghackt/Carplay-advanced-installer issue #44, the next turn on the HUD: hud.h hud_next): the maneuver after the one
     shown, once the iPhone has sent it (0x5202): the next in the current list (field 13), or the index after the shown one when the
     start marker was skipped (cur_view; iOS numbers its maneuvers on). Its step length is the distance from the shown maneuver to
     it, also in the iPhone's units. Not the start marker. Last in the record, so a long one can only cut this part. */
  if (st.has_cur) {
    u32 nx = cur == st.cur_idx && st.has_next ? st.next_idx : cur + 1;
    const struct rgs_man *N = man_get(nx);
    if (nx != cur && N->used && N->type != 11 && k < (int)sizeof b - 200) {
      char ns[24];
      ns[0] = 0; /* not "= \"\"": that zeroes the array with __aeabi_memclr8, which QNX's libc.so.3 lacks */
      if (N->dist)
        fmt_dist(ns, sizeof ns, N->dist, st.dist_units);
      k += snprintf(
          b + k, sizeof b - k,
          "next_maneuver_index:n:%u\nnext_maneuver_type:n:%u\nnext_maneuver_exit_angle:n:%d\nnext_maneuver_driving_side:n:%u\n"
          "next_maneuver_step_length:n:%u\nnext_maneuver_step_string::%s\n",
          nx, N->type, N->exit_angle, N->side, N->dist, ns);
    }
  }
  /* Only when it changed (1.3.1): iOS sends the whole route's maneuvers and lane sets at its start, and every message used to rewrite
     the file from the reader thread, which then reads the link again only when the file is written. */
  static char last[sizeof b];
  static int last_k = -1;
  if (k > (int)sizeof b - 1)
    k = (int)sizeof b - 1;
  if (k == last_k) {
    int q = 0;
    while (q < k && last[q] == b[q])
      q++;
    if (q == k)
      return;
  }
  /* One fixed record, written over the previous one (1.4.4, the file in RAM): QNX's /dev/shmem has no rename(), and O_TRUNC leaves a
     moment in which a reader finds the file empty (NBT-AAD found both on the head unit: main.cpp writeUiState).
     So the whole record goes in one write() at offset 0, padded with NULs to RG_PPS_SIZE: hud.h reads up to the first NUL, and a reader
     sees the old record or the new one, never a cut or empty one. */
  static char rec[RG_PPS_SIZE];
  memcpy(rec, b, (u32)k);
  memset(rec + k, 0, sizeof rec - (u32)k);
  int fd = r_open(p, 0x101 /* O_WRONLY | O_CREAT, no O_TRUNC */, 0644);
  if (fd < 0)
    return;
  r_write(fd, rec, sizeof rec);
  r_close(fd);
  memcpy(last, b, (u32)k);
  last_k = k;
}
/* LaneGuidanceInformation (0x5204): 1 LaneGuidanceIndex, 2 LaneInformation (one per lane, repeated), 3 description. Inside a
   LaneInformation: 0 position (u16, a new lane), 1 status (u8), 2 angles (s16 each, the TLV repeated or a list), 3 highlight angle (s16,
   1000 = none). Layout: libesoiap2's parseLaneInformation, as read by the community MIB2 implementation (rgd_tlv.c). Kept sorted by
   position, at most 8 lanes and 4 angles each. */
static void on_lanes(u32 idx, const u8 *p, u32 n) {
  u32 i = 0, cur = 0xffffffff;
  char b[200];
  int k, slot = key_slot(st.lanes, RG_LANESETS, sizeof st.lanes[0], idx, st.has_lane_idx, st.lane_idx, 0, 0);
  static struct rgs_lanes spare; /* one not kept: decoded for the log only */
  struct rgs_lanes *S = slot >= 0 ? &st.lanes[slot] : &spare;
  memset(S, 0, sizeof *S);
  S->used = slot >= 0;
  S->idx = idx;
  while (i + 4 <= n) {
    u32 ln = be16(p + i), id = be16(p + i + 2);
    if (ln < 4 || i + ln > n)
      break;
    if (id == 2) {
      const u8 *g = p + i + 4;
      u32 gn = ln - 4, j = 0;
      cur = 0xffffffff;
      while (j + 4 <= gn) {
        u32 sl = be16(g + j), sid = be16(g + j + 2);
        if (sl < 4 || j + sl > gn)
          break;
        const u8 *d = g + j + 4;
        u32 dn = sl - 4;
        if (sid == 0 || cur == 0xffffffff) {
          if (S->n >= 8)
            break;
          cur = S->n++;
          S->l[cur].hl = 1000;
          S->l[cur].pos = sid == 0 && dn ? uint_be(d, dn) : cur;
        }
        if (sid == 1 && dn)
          S->l[cur].status = d[0];
        else if (sid == 2)
          for (u32 q = 0; q + 2 <= dn && S->l[cur].na < 4; q += 2)
            S->l[cur].ang[S->l[cur].na++] = (s16)be16(d + q);
        else if (sid == 3 && dn >= 2)
          S->l[cur].hl = (s16)be16(d);
        j += sl;
      }
    }
    i += ln;
  }
  for (u32 a = 1; a < S->n; a++)
    for (u32 c = a; c && S->l[c - 1].pos > S->l[c].pos; c--) { /* left to right */
      __typeof__(st.lanes[0].l[0]) t = S->l[c];
      S->l[c] = S->l[c - 1];
      S->l[c - 1] = t;
    }
  k = snprintf(b, sizeof b, slot >= 0 ? "lanes %u:" : "lanes %u (not kept):", idx);
  for (u32 q = 0; q < S->n && k < 160; q++) {
    k += snprintf(b + k, sizeof b - k, " %u/%d/", S->l[q].status, (int)S->l[q].hl);
    for (u32 a = 0; a < S->l[q].na; a++)
      k += snprintf(b + k, sizeof b - k, a ? ",%d" : "%d", (int)S->l[q].ang[a]);
  }
  snprintf(b + k, sizeof b - k, "\n");
  if (rg_debug_log())
    log_text(b);
}
/* The exit number in a maneuver description ("Take exit 23B onto I-95": "23B"): the word "exit" followed by a token that starts
   with a digit. "" when there is none ("Take the exit", "exit onto"). */
static void exit_no(const char *d, char *o, u32 cap) {
  o[0] = 0;
  for (u32 i = 0; d[i]; i++) {
    if ((d[i] | 32) != 'e' || (d[i + 1] | 32) != 'x' || (d[i + 2] | 32) != 'i' || (d[i + 3] | 32) != 't')
      continue;
    if (i && (((d[i - 1] | 32) >= 'a' && (d[i - 1] | 32) <= 'z') || (d[i - 1] >= '0' && d[i - 1] <= '9')))
      continue;
    u32 j = i + 4;
    while (d[j] == ' ' || d[j] == '#')
      j++;
    if (d[j] < '0' || d[j] > '9')
      continue;
    u32 k = 0;
    while (((d[j] >= '0' && d[j] <= '9') || ((d[j] | 32) >= 'a' && (d[j] | 32) <= 'z')) && k + 1 < cap)
      o[k++] = d[j++];
    o[k] = 0;
    return;
  }
}
/* ExitInfo text -> the exit number only ("Exit 23B" -> "23B", "23B" -> "23B"); "" when it has no digit */
static void exit_from(char *o, u32 cap, const char *t) {
  exit_no(t, o, cap);
  if (o[0])
    return;
  while (*t == ' ' || *t == '#')
    t++;
  u32 k = 0;
  while (((*t >= '0' && *t <= '9') || ((*t | 32) >= 'a' && (*t | 32) <= 'z')) && k + 1 < cap)
    o[k++] = *t++;
  o[k] = 0;
  if (o[0] < '0' || o[0] > '9')
    o[0] = 0;
}
/* ---- an exit angle the iPhone did not send (1.4.4, ghackt issue #4, 2026-11-21: KakaoNavi on a 2211 F30, HUD-only 1.4.1) ----------------
   The roundabout picture turns by JunctionElementExitAngle (0x5202 field 11). An app that sends none (or 0) got a roundabout drawn
   straight through while the phone showed the 9 or 2 o'clock exit. Only then, and only for the pictures that are drawn by their angle
   (roundabouts: types 6, 7, 28..46 or junction type 1; and 0, 3, 5, drawn by the angle too), the angle is taken from:
     1  the description's clock direction, as Korean navigation apps write it ("9시 방향": 9 o'clock = -90, 2 = +60, 12 = 0) or
        "<n> o'clock"; for a non-roundabout type only with 방향 / 출구 ("direction" / "exit") after it;
     2  roundabout exit n (types 28..46) on the junction's roads (field 10): the n-th road met going round, anticlockwise in right-hand
        traffic (the highest angle first, the entry behind left out), clockwise in left-hand traffic.
   Else it stays 0, as before. */
static int rb_type(u32 t) {
  return t == 6 || t == 7 || (t >= 28 && t <= 46);
}
static int u8at(const char *s, u32 i, u8 a, u8 b, u8 c) {
  return (u8)s[i] == a && (u8)s[i + 1] == b && (u8)s[i + 2] == c;
}
/* 1..12 just before position e (digits, one blank allowed), 0 = none */
static u32 clock_number(const char *s, u32 e) {
  if (e && s[e - 1] == ' ')
    e--;
  u32 v = 0, m = 1, nd = 0;
  while (e && nd < 2 && s[e - 1] >= '0' && s[e - 1] <= '9') {
    v += (u32)(s[e - 1] - '0') * m;
    m = m * 10;
    e--;
    nd++;
  }
  if (!nd || (e && s[e - 1] >= '0' && s[e - 1] <= '9'))
    return 0;
  return v >= 1 && v <= 12 ? v : 0;
}
static int clock_angle(const char *s, int roundabout, int *out) {
  u32 n = 0;
  while (s[n])
    n++;
  for (u32 i = 0; i + 3 <= n; i++) {
    u32 v = 0;
    if (u8at(s, i, 0xEC, 0x8B, 0x9C)) { /* 시 */
      u32 j = i + 3;
      if (j < n && s[j] == ' ')
        j++;
      int dir = j + 6 <= n && ((u8at(s, j, 0xEB, 0xB0, 0xA9) && u8at(s, j + 3, 0xED, 0x96, 0xA5)) || /* 방향 */
                               (u8at(s, j, 0xEC, 0xB6, 0x9C) && u8at(s, j + 3, 0xEA, 0xB5, 0xAC)));  /* 출구 */
      if (roundabout || dir)
        v = clock_number(s, i);
    } else if (i + 7 <= n && s[i] == 'o' && s[i + 1] == '\'' && s[i + 2] == 'c' && s[i + 3] == 'l' && s[i + 4] == 'o' &&
               s[i + 5] == 'c' && s[i + 6] == 'k')
      v = clock_number(s, i);
    else if (i + 9 <= n && s[i] == 'o' && u8at(s, i + 1, 0xE2, 0x80, 0x99) && s[i + 4] == 'c' && s[i + 5] == 'l' &&
             s[i + 6] == 'o' && s[i + 7] == 'c' && s[i + 8] == 'k') /* o’clock */
      v = clock_number(s, i);
    if (v) {
      int a = (int)v * 30;
      *out = a > 180 ? a - 360 : a == 360 ? 0 : a;
      return 1;
    }
  }
  return 0;
}
static int nth_exit(const struct rgs_man *M, u32 nth, int *out) {
  int r[8];
  u32 k = 0;
  for (u32 i = 0; i < M->nang && k < 8; i++)
    if (M->ang[i] > -160 && M->ang[i] < 160) /* not the entry, behind */
      r[k++] = M->ang[i];
  if (!nth || nth > k)
    return 0;
  for (u32 i = 1; i < k; i++) /* the order met going round: right first (anticlockwise), left first in left-hand traffic */
    for (u32 j = i; j > 0 && (M->side == 1 ? r[j] < r[j - 1] : r[j] > r[j - 1]); j--) {
      int t = r[j];
      r[j] = r[j - 1];
      r[j - 1] = t;
    }
  *out = r[nth - 1];
  return 1;
}
static void exit_fallback(struct rgs_man *M) {
  if (M->exit_angle)
    return;
  int rb = rb_type(M->type) || M->jtype == 1, a = 0;
  if (!rb && M->type != 0 && M->type != 3 && M->type != 5)
    return;
  if (clock_angle(M->desc, rb, &a)) {
    M->exit_angle = a;
    M->angle_src = 1;
  } else if (M->type >= 28 && M->type <= 46 && nth_exit(M, M->type - 27, &a)) {
    M->exit_angle = a;
    M->angle_src = 2;
  }
}

static void rr_state(u32 old_rs, u32 rs);
static void on_rg_locked(u32 mid, const u8 *p, u32 n);
static void kick(void) {
#ifdef RGHOOK_KOMBI
  rgk_kick();
#endif
#ifdef RGHOOK_MOST
  rgh_kick();
#endif
}
static void on_rg(u32 mid, const u8 *p, u32 n) {
  st_lock();
  u32 rs0 = st.route_state;
  on_rg_locked(mid, p, n);
  if (mid == 0x5201)
    rr_state(rs0, st.route_state);
  st_unlock();
  kick();
}
static void on_rg_locked(u32 mid, const u8 *p, u32 n) {
#ifdef RGHOOK_KOMBI
  u32 old_cur = st.cur_idx, had_cur = st.has_cur, old_rs = st.route_state;
  u32 old_lane = st.lane_idx, had_lane = st.has_lane_idx, explicit_lane = 0;
  u32 d2_fields = 0, d2_old_dist = st.dist;
  u32 bt_dist = 0, bt_text = 0, bt_show = 0, lp_dest_changed = 0;
  u32 ic_fields = 0, ic_old_next = st.next_idx, ic_old_third = st.ic_third,
      ic_old_list3 = st.ic_list3, ic_old_rem = st.rem;
  int lp_old_off = st.has_lane_show && !st.lane_show;
  int kk_old_show = st.has_lane_show && st.lane_show, got13 = 0; /* CPA Refine 1.1.0 */
  int ic_old_visible = st.has_lane_show && st.lane_show && !kl.blocked && !kl.need_ref;
  char ic_old_dest[128];
  int ic_old_tmap = !strcmp(st.src,"TMAP");
  if (mid == 0x5201) memcpy(ic_old_dest, st.dest, sizeof ic_old_dest);
  static u32 d2_seq, d2_logged;
  const int gs = rg_g_series(), d2_trace = gs && mid == 0x5201 && rg_debug_log();
  u32 d2_rx_ms = d2_trace ? rg_now_ms() : 0;
#endif
  char b[600];
  int k = snprintf(b, sizeof b, "RG 0x%04X", mid);
  u32 idx = 0xffffffff;
  u32 i = 0;
  while (i + 4 <= n) {
    u32 ln = be16(p + i), id = be16(p + i + 2);
    if (ln < 4 || i + ln > n)
      break;
    const u8 *d = p + i + 4;
    u32 dn = ln - 4;
    int str = dn > 1 && d[dn - 1] == 0;
    for (u32 q = 0; str && q + 1 < dn; q++)
      if (d[q] < 0x20 && d[q] != '\n')
        str = 0;
    if (k < 520) {
      if (str)
        k += snprintf(b + k, sizeof b - k, " %u=\"%s\"", id, (const char *)d);
      else {
        k += snprintf(b + k, sizeof b - k, " %u=", id);
        for (u32 q = 0; q < dn && q < 12 && k < 560; q++)
          k += snprintf(b + k, sizeof b - k, "%02x", d[q]);
      }
      /* 1.5.4: snprintf returns what it would have written, not what fitted: a string field longer than the line (the tests' 21 KB
         road; 256 Hangul characters are 768 bytes) left k past b, and the next snprintf (b + k, sizeof b - k) wrote outside it:
         mm-ipod crashed or its stack was overwritten (valgrind; the tests' long-packet case failed now and then). The line is cut. */
      if (k > (int)sizeof b - 1)
        k = (int)sizeof b - 1;
    }
    if (mid == 0x5201) {
#ifdef RGHOOK_KOMBI
      if (d2_trace && id < 32) d2_fields |= (1u << id);
      if (gs && id < 32 && dn) ic_fields |= (1u << id);
      if (gs && id == 10 && dn == 4) bt_dist = 1;
      if (gs && id == 11 && dn > 1) bt_text = 1;
      if (gs && id == 18 && dn >= 1) bt_show = 1;
#endif
      switch (id) {
        case 1: {
          u32 rs = uint_be(d, dn);
          if (rs == 3 && st.route_state != 3) { /* v1.8.03: a route being loaded: hud.h's departure screen follows it */
            u32 t = rg_now_ms();
            st.load_ms = t ? t | 1 : (st.load_ms + 2) | 1; /* never 0, another each time */
          }
          st.route_state = rs;
          break;
        }
        case 2:
          st.maneuver_state = uint_be(d, dn);
          break;
        case 3:
          cpstr(st.road, sizeof st.road, d, dn);
          break;
        case 4:
#ifdef RGHOOK_KOMBI
          if (gs) {
            char dest[sizeof st.dest];
            cpstr(dest, sizeof dest, d, dn);
            if (strcmp(dest, st.dest)) lp_dest_changed = 1;
          }
#endif
          cpstr(st.dest, sizeof st.dest, d, dn);
          break;
        case 5:
          st.eta = uint_be(d, dn);
          break;
        case 7:
          st.rem = uint_be(d, dn);
          break;
        case 8:
          cpstr(st.rem_s, sizeof st.rem_s, d, dn);
          break;
        case 9:
          st.rem_units = uint_be(d, dn);
          break;
        case 10:
          st.dist = uint_be(d, dn);
          break;
        case 11:
          cpstr(st.dist_s, sizeof st.dist_s, d, dn);
          break;
        case 12:
          st.dist_units = uint_be(d, dn);
          break;
        case 13: /* ManeuverCurrentList: the maneuvers the iPhone shows now, u16 each; the first is the current one */
          if (dn >= 2) {
#ifdef RGHOOK_KOMBI
            got13 = 1;
#endif
            st.cur_idx = be16(d);
            st.has_cur = 1;
            st.has_next = dn >= 4;
            st.next_idx = dn >= 4 ? be16(d + 2) : 0;
            st.ic_list3 = dn == 6;
            st.ic_third = dn == 6 ? be16(d + 4) : 0;
          }
          break;
        case 19:
          cpstr(st.src, sizeof st.src, d, dn);
          break;
        case 16:
          if (dn >= 1) {
            st.lane_idx = uint_be(d, dn);
            st.has_lane_idx = 1;
#ifdef RGHOOK_KOMBI
            explicit_lane = 1;
#endif
          }
          break;
        case 18:
          if (dn >= 1) {
            st.lane_show = uint_be(d, dn) != 0;
            st.has_lane_show = 1;
          }
          break;
      }
    }
    if (mid == 0x5202 || mid == 0x5204) {
      if (id == 1)
        idx = uint_be(d, dn);
    }
    i += ln;
  }
#ifdef RGHOOK_KOMBI
  if (gs && mid == 0x5201) {
    /* CPA Refine 1.1.0 (KakaoNavi, 2026-12-16 08:30 KST: a new route started with the old route's destination flag for 0.2 s):
       a route that ended (state 0 / 2) more than 8 s ago and a new one's first Route Set without its maneuver list (field 13):
       the current index is still the old route's. It is forgotten until the new list comes. */
    {
      u32 t = rg_now_ms();
      if ((st.route_state == 0 || st.route_state == 2) && st.route_state != old_rs && t)
        kl.r0_ms = t;
      if (st.route_state == 1 && old_rs != 1 && !got13 && kl.r0_ms && t && t - kl.r0_ms > 8000 && st.has_cur) {
        st.has_cur = 0;
        if (rg_debug_log())
          log_text("CPA Refine: a new route without its maneuver list: the old route's maneuver forgotten\n");
      }
      if (st.route_state == 1 && got13)
        kl.r0_ms = 0;
    }
    // Missing/uncertain route identity disables only the fast path. Do not guess from Field 17.
    if (lp_dest_changed || st.route_state != old_rs) lp_boundary();
    if (!had_cur || old_cur != st.cur_idx || st.route_state != 1)
      lp_ref_valid = lp_dist_valid = 0;
    if (st.has_lane_show && !st.lane_show) lp_ref_valid = 0;
    if (st.has_cur && st.route_state == 1 && bt_dist && bt_text) lp_dist_valid = 1;
    if (explicit_lane && st.has_cur && st.route_state == 1 &&
        st.has_lane_show && st.lane_show) {
      lp_ref_valid = 1;
      lp_ref_idx = st.lane_idx;
      lp_ref_cur = st.cur_idx;
    }
    int route_boundary = st.route_state != old_rs && (st.route_state == 5 || st.route_state == 2);
    int changed = had_cur && st.has_cur && old_cur != st.cur_idx;
    const u32 required = (1u<<1)|(1u<<4)|(1u<<7)|(1u<<10)|(1u<<11)|(1u<<13)|(1u<<16)|(1u<<18);
    const struct rgs_lanes *ic_row = had_lane ? lanes_get(old_lane) : 0;
    int ic_alias = rg_g30_value(CC_B3) && changed && !route_boundary &&
      old_rs == 1 && st.route_state == 1 && ic_old_tmap && !strcmp(st.src,"TMAP") &&
      (ic_fields & required) == required && ic_old_dest[0] && !strcmp(ic_old_dest,st.dest) &&
      bt_dist && bt_text && bt_show && d2_old_dist > 30 && st.dist == d2_old_dist && st.rem == ic_old_rem &&
      (!bt.pending || bt.dist_evidence) &&
      ic_old_visible && explicit_lane && st.lane_show && st.lane_idx == old_lane && ic_row && ic_row->n &&
      ic_old_list3 && st.ic_list3 && old_cur < ic_old_next && ic_old_next < ic_old_third &&
      ic_old_third < st.cur_idx && st.cur_idx < st.next_idx && st.next_idx < st.ic_third &&
      ic_same_man(old_cur,st.cur_idx) && ic_same_man(ic_old_next,st.next_idx) &&
      ic_same_man(ic_old_third,st.ic_third);
    /* IC-02: only recognize the observed near-turn sequence: a different,
       freshly received lane set is explicitly selected while old lanes were
       off, followed promptly by an advancing maneuver list.  Do not release
       the blocked row until a separate distance message matches the new
       maneuver record. Any route/destination change discards the candidate. */
    u32 lp_now = rg_now_ms();
    int lp_cont = old_rs == 1 && st.route_state == 1 && ic_old_tmap && !strcmp(st.src,"TMAP") &&
      (ic_fields & ((1u<<1)|(1u<<4))) == ((1u<<1)|(1u<<4)) &&
      ic_old_dest[0] && !strcmp(ic_old_dest,st.dest);
    int lp_explicit = explicit_lane && bt_show && st.lane_show;
    if (!lp_cont || (bt_show && !st.lane_show) || (explicit_lane && kl.lp_ref_ms && st.lane_idx != kl.lp_ref_idx))
      kl.lp_ref_ms = 0;
    if (!lp_cont || (bt_show && !st.lane_show) || (explicit_lane && kl.lp_pending && st.lane_idx != kl.lp_target_ref))
      kl.lp_pending = 0;
    if (lp_cont && !changed && had_cur && had_lane && lp_old_off && lp_explicit &&
        old_lane != st.lane_idx && d2_old_dist <= 10 && st.dist == d2_old_dist &&
        lp_now && kl.lp_rx_ms && lp_now-kl.lp_rx_ms <= 120 && kl.lp_rx_cur == old_cur &&
        kl.lp_rx_idx == st.lane_idx && lanes_get(st.lane_idx) && lanes_get(st.lane_idx)->n) {
      kl.lp_ref_ms=lp_now; kl.lp_ref_idx=st.lane_idx; kl.lp_ref_cur=old_cur;
    }
    int lp_cross = rg_g30_value(CC_B3) && lp_cont && changed && !route_boundary &&
      (ic_fields & required) == required && lp_explicit && lp_now && kl.lp_ref_ms &&
      lp_now-kl.lp_ref_ms <= 120 && kl.lp_ref_cur == old_cur && kl.lp_ref_idx == st.lane_idx &&
      old_lane == st.lane_idx && d2_old_dist <= 10 && st.dist == d2_old_dist && st.rem == ic_old_rem &&
      ic_old_list3 && st.ic_list3 && old_cur < ic_old_next && ic_old_next < ic_old_third &&
      ic_old_third < st.cur_idx && st.cur_idx < st.next_idx && st.next_idx < st.ic_third &&
      man_get(st.cur_idx)->used && man_get(st.cur_idx)->dist > d2_old_dist &&
      lanes_get(st.lane_idx) && lanes_get(st.lane_idx)->n;
    /* Use only a fresh row explicitly selected under this current maneuver.
       Capture before a transient OFF overwrites the reference; activate after
       the independent distance evidence matches the maneuver's segment distance. */
    int hw_full = (ic_fields & required)==required;
    int hw_alias = rg_g30_value(CC_B3) && hw.phase==2 && hw.gen==lp_gen && hw.cur==old_cur && changed && lp_cont && hw_full &&
      hw_exit(man_get(st.cur_idx)) && st.dist==d2_old_dist && st.rem==ic_old_rem &&
      ic_old_list3 && st.ic_list3 && old_cur<ic_old_next && ic_old_next<ic_old_third &&
      ic_old_third<st.cur_idx && st.cur_idx<st.next_idx && st.next_idx<st.ic_third &&
      ic_same_man(old_cur,st.cur_idx) && ic_same_man(ic_old_next,st.next_idx) &&
      ic_same_man(ic_old_third,st.ic_third) &&
      ((lp_explicit && st.lane_idx==hw.ref) || (bt_show && !st.lane_show && explicit_lane && st.lane_idx==0));
    /* Destination change must also invalidate the sender's displayed row:
       dropping only this cache is interpreted as missing data by steadyLanesG. */
    if (hw.phase>=2 && lp_dest_changed) {
      kl_boundary(had_lane,old_lane,1);
      if(rg_debug_log()) log_text("HW-01: destination changed; invalidate displayed row\n");
    }
    if (hw.phase && (!lp_cont || hw.gen!=lp_gen || !hw_exit(man_get(st.cur_idx)) ||
        (changed && !hw_alias))) hw_clear();
    if (hw_alias) hw.cur=st.cur_idx;
    if (ic_alias || hw_alias) {
      /* Preserve the sender's logical maneuver identity, so a renumbering
         neither redraws the graph nor resets the lane-away/confirmation state. */
      if (!kl.ic_alias_valid) kl.ic_alias_index = old_cur;
      kl.ic_alias_valid = 1;
      memset(&bt, 0, sizeof bt);
      if (rg_debug_log()) {
        char ib[180];
        snprintf(ib,sizeof ib,"IC-01: equivalent maneuver list renumbered %u->%u; retained explicit lane reference %u; logical=%u\n",old_cur,st.cur_idx,st.lane_idx,kl.ic_alias_index);
        log_text(ib);
      }
    } else if (route_boundary || changed) {
      /* v2.0 (a G30 530i's log, Naver Map, 2026-12-13): Naver changes the lane reference (field 16) for the coming maneuver
         20..60 ms before the maneuver itself changes, and sends the same reference all through it; blocking that reference as the
         old maneuver's left the whole maneuver without lanes. A reference changed under the same maneuver within 1 s before the
         change is taken as the new maneuver's: the one before it is blocked instead. TMAP (new reference after the change, the
         rule's origin) as before. */
      u32 bl = old_lane;
      if (!route_boundary && strcmp(st.src, "TMAP") && kl.pre_ms && lp_now && lp_now - kl.pre_ms <= 1000 &&
          kl.pre_cur == old_cur && kl.pre_from != old_lane) {
        bl = kl.pre_from;
        if (rg_debug_log()) {
          char ib[140];
          snprintf(ib, sizeof ib, "v2.0 G series lanes: reference %u came %u ms before maneuver %u: taken as its own\n", old_lane,
                   lp_now - kl.pre_ms, st.cur_idx);
          log_text(ib);
        }
      }
      kl.pre_ms = 0;
      /* CPA Refine 1.1.0 (KakaoNavi, 2026-12-16 13:02 KST: a left turn's whole 500 m without its lanes): Kakao sends the coming
         maneuver's lane set (0x5204) and turns "showing" on 100-200 ms before the maneuver changes, under the same reference it had
         (index 0 all along), so nothing marks the reference as new and the rule above blocked it for the whole maneuver. A set or
         "showing" on for this reference under the old maneuver within 1 s before the change is taken as the new maneuver's. TMAP
         as before. */
      int kk_own = !route_boundary && strcmp(st.src, "TMAP") && kl.kk_ms && lp_now && lp_now - kl.kk_ms <= 1000 &&
                   kl.kk_cur == old_cur && kl.kk_idx == old_lane && st.lane_idx == old_lane;
      if (kk_own && rg_debug_log()) {
        char ib[140];
        snprintf(ib, sizeof ib, "CPA Refine lanes: set %u came %u ms before maneuver %u: taken as its own\n", old_lane,
                 lp_now - kl.kk_ms, st.cur_idx);
        log_text(ib);
      }
      kl.kk_ms = 0;
      kl_boundary(kk_own ? 0 : had_lane, bl, route_boundary);
      if (lp_cross) { kl.lp_pending=1; kl.lp_target=st.cur_idx; kl.lp_target_ref=st.lane_idx; }
    }
    int bt_new = 0; /* v1.9.03: only a subsequent message can prove the new distance. */
    if (st.route_state != 1 || old_rs != 1) memset(&bt, 0, sizeof bt);
    else if (changed && !ic_alias && !hw_alias) {
      bt_new = 1;
      memset(&bt, 0, sizeof bt);
      bt.started = rg_now_ms();
      bt.pending = bt.started != 0;
      bt.idx = st.cur_idx;
      bt.old_dist = d2_old_dist;
    }
    if (bt.pending && bt.idx == st.cur_idx && !bt_new) {
      if (bt_dist && bt_text) bt.dist_evidence = 1;
      if (bt_show) bt.off_evidence = !st.lane_show;
    }
    if (kl.lp_pending && !changed && lp_cont && bt.pending && bt.idx == kl.lp_target &&
        st.cur_idx == kl.lp_target && lp_explicit && st.lane_idx == kl.lp_target_ref &&
        bt_dist && bt_text && bt.dist_evidence && lp_now && lp_now-bt.started <= rg_g30_value(CC_HOLD) &&
        man_get(st.cur_idx)->used && st.dist == man_get(st.cur_idx)->dist &&
        lanes_get(st.lane_idx) && lanes_get(st.lane_idx)->n) {
      kl.blocked=0; kl.lp_pending=0;
      if (rg_debug_log()) log_text("IC-02: pre-referenced fresh lane accepted after new maneuver distance\n");
    }
    if (explicit_lane && st.route_state != 5 && st.route_state != 2) {
      kl.need_ref = 0;
      if (kl.blocked && st.lane_idx != kl.blocked_idx) kl.blocked = 0;
    }
    if (hw.phase && hw.cur==st.cur_idx && explicit_lane && bt_show &&
        ((st.lane_show && st.lane_idx!=hw.ref) || (!st.lane_show && st.lane_idx!=0 && st.lane_idx!=hw.ref))) hw_clear();
    /* A changed same-index row needs a fresh explicit selection. Retain the
       established maneuver identity, not the old recommendation as evidence.
       A mid-segment update need not equal the initial segment distance. */
    if (hw.phase==3) {
      const struct rgs_lanes *replacement=lanes_get(hw.ref);
      if (!lp_now || lp_now-hw.started>rg_g30_value(CC_HOLD) ||
          (bt_dist && st.dist>hw.least && st.dist-hw.least>rg_g30_value(CC_AWAY))) hw_clear();
      else if (hw_full && !changed && lp_explicit && st.lane_idx==hw.ref &&
          !kl.need_ref && !kl.blocked && bt_dist && bt_text && st.dist<=st.rem &&
          (!bt.pending || bt.dist_evidence) && hw_row_valid(replacement) &&
          replacement->lp_gen==lp_gen && man_get(st.cur_idx)->lp_gen==lp_gen) {
        hw.row=*replacement; hw.phase=2;
        if(st.dist<hw.least) hw.least=st.dist;
        if(rg_debug_log()) log_text("HW-01: updated exit row explicitly confirmed\n");
      }
    }
    if (lp_cont && hw_full && !changed && lp_explicit && !kl.need_ref && !kl.blocked &&
        hw_exit(man_get(st.cur_idx)) && lp_now && kl.lp_rx_ms && lp_now-kl.lp_rx_ms<=rg_g30_value(CC_HOLD) &&
        kl.lp_rx_cur==st.cur_idx && kl.lp_rx_idx==st.lane_idx &&
        (!hw.phase || hw.ref!=st.lane_idx) && hw_row_valid(lanes_get(st.lane_idx)) &&
        lanes_get(st.lane_idx)->lp_gen==lp_gen && man_get(st.cur_idx)->lp_gen==lp_gen) {
      hw.phase=1; hw.cur=st.cur_idx; hw.ref=st.lane_idx; hw.started=lp_now; hw.gen=lp_gen;
      hw.row=*lanes_get(st.lane_idx);
      if(rg_debug_log()) log_text("HW-01: candidate captured\n");
    }
    if(hw.phase==1) {
      if(!lp_now || lp_now-hw.started>rg_g30_value(CC_HOLD)) hw_clear();
      else if(hw_full && bt_dist && bt_text && st.dist==man_get(st.cur_idx)->dist &&
              st.dist<=st.rem && (!bt.pending || bt.dist_evidence)) {
        hw.phase=2; hw.least=st.dist;
        if(rg_debug_log()) log_text("HW-01: exit row confirmed\n");
      }
    } else if(hw.phase==2 && bt_dist && bt_text) {
      if(st.dist>hw.least && st.dist-hw.least>rg_g30_value(CC_AWAY)) hw_clear();
      else if(st.dist<hw.least) hw.least=st.dist;
    }
    if (!kk_old_show && st.has_lane_show && st.lane_show && had_cur && st.has_cur && !changed && lp_now) {
      kl.kk_ms = lp_now; kl.kk_idx = st.lane_idx; kl.kk_cur = st.cur_idx;  /* CPA Refine 1.1.0: see the maneuver change above */
    }
    if (explicit_lane && had_lane && had_cur && st.has_cur && !changed && st.lane_idx != old_lane && lp_now) {
      kl.pre_ms = lp_now; kl.pre_from = old_lane; kl.pre_cur = st.cur_idx;  /* v2.0: see the maneuver change above */
    }
    if (changed || lp_dest_changed || old_rs != st.route_state) kl.fr_update_ms = 0;
    if (i == n && st.has_cur && st.route_state == 1 && bt_dist && bt_text && st.dist_s[0] && lp_now) {
      ++kl.fr_update_seq; if (!kl.fr_update_seq) ++kl.fr_update_seq;
      kl.fr_update_ms = lp_now;
    }
  }
#endif
  if (mid == 0x5204 && idx != 0xffffffff) {
    on_lanes(idx, p, n);
#ifdef RGHOOK_KOMBI
    if (gs && st.route_state == 1 && st.has_cur && lanes_get(idx) && lanes_get(idx)->n) {
      kl.lp_rx_ms=rg_now_ms(); kl.lp_rx_idx=idx; kl.lp_rx_cur=st.cur_idx;
    }
    if (gs && st.has_cur && lanes_get(idx) && lanes_get(idx)->n) {  /* CPA Refine 1.1.0: KakaoNavi's set before its maneuver */
      u32 t = rg_now_ms();
      if (t) { kl.kk_ms = t; kl.kk_idx = idx; kl.kk_cur = st.cur_idx; }
    }
    if (gs) {
      int slot = key_find(st.lanes, RG_LANESETS, sizeof st.lanes[0], idx);
      if (slot >= 0 && st.lanes[slot].n && st.route_state == 1)
        st.lanes[slot].lp_gen = lp_gen;
    }
    if(gs && hw.phase && idx==hw.ref && !hw_same_row(&hw.row,lanes_get(idx))) {
      const struct rgs_lanes *replacement=lanes_get(idx);
      if ((hw.phase==2 || hw.phase==3) && hw.gen==lp_gen && hw.cur==st.cur_idx &&
          st.route_state==1 && hw_row_valid(replacement) && replacement->lp_gen==lp_gen) {
        if(hw.phase==2) { hw.phase=3; hw.started=rg_now_ms(); }
      } else hw_clear();
    }
    if (gs && kl.blocked && idx == kl.blocked_idx) {
      const struct rgs_lanes *fresh = lanes_get(idx);
      if (fresh && fresh->n) kl.blocked = 0;
    }
#endif
  }
  if (mid == 0x5202 && idx != 0xffffffff) {
    /* v1.6 (bugfinderx 1.6.3; J29 / A90 Supra, Google Maps and Apple Maps: wrong arrows, flickering): a maneuver already kept that
       comes again without its ManeuverType (field 3) is an update of some of its fields: those are taken and the rest kept. Until
       v1.5 it replaced the maneuver, whose type became 0 (straight on) and its street empty until the whole maneuver came again.
       One with its type replaces it, as before (a new route numbers its maneuvers from the start again). */
    int typed = 0;
    for (u32 q = 0; q + 4 <= n;) {
      u32 ln = be16(p + q);
      if (ln < 4 || q + ln > n)
        break;
      if (be16(p + q + 2) == 3)
        typed = 1;
      q += ln;
    }
    int kept = key_find(st.man, RG_MANS, sizeof st.man[0], idx);
    int merge = !typed && kept >= 0;
    int slot = merge ? kept : key_slot(st.man, RG_MANS, sizeof st.man[0], idx, st.has_cur, st.cur_idx, st.has_next, st.next_idx);
    static struct rgs_man spare; /* one not kept */
    struct rgs_man *M = slot >= 0 ? &st.man[slot] : &spare;
    if (!merge)
      memset(M, 0, sizeof *M);
    M->used = slot >= 0;
    M->idx = idx;
    if (merge && rg_debug_log()) {
      char mb[64];
      snprintf(mb, sizeof mb, "RG maneuver %u updated without its type: the rest kept\n", idx);
      log_text(mb);
    }
    if (slot < 0 && rg_debug_log()) {
      char nb[64];
      snprintf(nb, sizeof nb, "RG maneuver %u not kept (store full)\n", idx);
      log_text(nb);
    }
    i = 0;
    while (i + 4 <= n) {
      u32 ln = be16(p + i), id = be16(p + i + 2);
      if (ln < 4 || i + ln > n)
        break;
      const u8 *d = p + i + 4;
      u32 dn = ln - 4;
      if (id == 2)
        cpstr(M->desc, sizeof M->desc, d, dn);
      else if (id == 3)
        M->type = uint_be(d, dn);
      else if (id == 4)
        cpstr(M->road, sizeof M->road, d, dn);
      else if (id == 5)
        M->dist = uint_be(d, dn);
      else if (id == 11) {
        M->exit_angle = (s16)uint_be(d, dn);
        M->angle_src = 0;
      } else if (id == 9)
        M->jtype = uint_be(d, dn);
      else if (id == 10) {
        M->nang = 0; /* an update brings them all again */
        for (u32 q = 0; q + 2 <= dn && M->nang < 8; q += 2)
          M->ang[M->nang++] = (s16)be16(d + q); /* JunctionElementAngle, one per road */
      }
      else if (id == 8)
        M->side = uint_be(d, dn); /* DrivingSide: 0 right-hand traffic, 1 left-hand */
      else if (id != 1 && id != 6 && id != 7 && dn >= 2 && dn <= 18 && M->exit[0] == 0) {
        /* any other text field with a digit in it is taken as the ExitInfo the iPhone sends when SupportsExitInfo was asked for
           ("23B", "Exit 23B"): printable, ends in NUL (binary and number fields do not) */
        u32 q = 0, dig = 0;
        while (q + 1 < dn && d[q] >= 0x20 && d[q] < 0x7f) {
          if (d[q] >= '0' && d[q] <= '9')
            dig = 1;
          q++;
        }
        if (q + 1 == dn && d[q] == 0 && dig)
          exit_from(M->exit, sizeof M->exit, (const char *)d);
      }
      i += ln;
    }
    exit_fallback(M);
#ifdef RGHOOK_KOMBI
    if (gs && typed && M->used && st.route_state == 1) M->lp_gen = lp_gen;
#endif
    if (M->angle_src && k < 560)
      k += snprintf(b + k, sizeof b - k, " (exit angle %d from the %s)", (int)M->exit_angle,
                    M->angle_src == 1 ? "description" : "exit number");
  }
  if (k > (int)sizeof b - 2) /* 1.5.4: room for the newline, whatever came before (see above) */
    k = (int)sizeof b - 2;
  snprintf(b + k, sizeof b - k, "\n");
  if (rg_debug_log())
    log_text(b);
#ifdef RGHOOK_KOMBI
  if (d2_trace) {
    ++d2_seq;
    /* observation only (the G30 owner's "D2"); v1.9.01: at most 2000 lines a session */
    if (d2_logged < rg_g30_value(CC_D2)) {
      char d2[260];
      ++d2_logged;
      snprintf(d2, sizeof d2,
        "D2 RX seq=%u mono_ms=%u fields=%08x rs=%u ms=%u old_idx=%u idx=%u has_cur=%u old_dist=%u dist=%u lane=%u has_lane=%u show=%u has_show=%u epoch=%u\n",
        d2_seq, d2_rx_ms, d2_fields, st.route_state, st.maneuver_state,
        old_cur, st.cur_idx, st.has_cur, d2_old_dist, st.dist,
        st.lane_idx, st.has_lane_idx, st.lane_show, st.has_lane_show, kl.epoch);
      log_text(d2);
    } else if (d2_logged == rg_g30_value(CC_D2)) {
      ++d2_logged;
      log_text("D2 LIMIT reached; later RX records omitted\n");
    }
  }
#endif
  static u32 logged_state = 0xffffffff; /* without debug_log: only the route's state changes (started, ended) */
  if (mid == 0x5201 && st.route_state != logged_state) {
    logged_state = st.route_state;
    if (!rg_debug_log()) {
      snprintf(b, sizeof b, "RG route_state %u\n", st.route_state);
      log_text(b);
    }
  }
  publish();
}

/* ---------------- link layer ---------------- */
static void fix_packet(u8 *pk, u32 n) {
  wbe16(pk + 2, n);
  pk[8] = checksum(pk, 8);
  if (n > 9)
    pk[n - 1] = checksum(pk + 9, n - 10);
}
/* our own control message to the iPhone, k bytes with its 6-byte header: the next link sequence number, delta + 1.
   CPA Refine 1.4.8_Test: 1 = sent. A write that fails (nothing went out) counts nothing: the numbers were moved on before whatever
   write() said, so the next packet left a gap on the link. The rest of a short write is finished here, as in write() below. */
static int inject_msg(u8 *m, u32 k, u32 mid) {
  u8 pk[80];
  m[0] = 0x40;
  m[1] = 0x40;
  wbe16(m + 2, k);
  wbe16(m + 4, mid);
  pk[0] = 0xff;
  pk[1] = 0x5a;
  pk[4] = ACK;
  pk[5] = (u8)(last_out_seq + 1);
  pk[6] = (u8)last_in_seq;
  pk[7] = (u8)ctl_sess;
  memcpy(pk + 9, m, k);
  fix_packet(pk, 9 + k + 1);
  long n = 9 + k + 1, w = r_write(transport_fd, pk, n);
  if (w <= 0) {
    static int said;
    if (!said)
      log_text("inject: the transport took nothing: again with the next message\n");
    said = 1;
    return 0;
  }
  for (int tries = 0; w < n && tries < 500; tries++) {
    long r = r_write(transport_fd, pk + w, n - w);
    if (r > 0)
      w += r;
    else
      usleep(2000);
  }
  if (w < n)
    log_text("inject: transport stalled, part of a packet not sent\n");
  last_out_seq = (last_out_seq + 1) & 0xff;
  delta = (delta + 1) & 0xff;
  return 1;
}
static int inject_start(void) {
  u8 m[64];
  u32 k = 6;
  k += tlv16(m + k, 0, RG_COMP_ID);
  k += tlv(m + k, 1, 0, 0);
  k += tlv(m + k, 2, 0, 0);
  k += tlv(m + k, 3, 0, 0); /* component, request SourceName, SourceSupportsRouteGuidance, SupportsExitInfo */
  if (!inject_msg(m, k, 0x5200))
    return 0;
  injected = 1;
  char b[96];
  snprintf(b, sizeof b, "inject StartRouteGuidanceUpdates seq=%u (delta now %u)\n", last_out_seq, delta);
  log_text(b);
  return 1;
}

/* CPA Refine 1.4.7_Test (the car, 2026-12-25 12:59 and 13:50, KakaoNavi still guiding on the CarPlay screen): connected again within a
   route, the iPhone names the route (state 1) for about 4 s, then says state 0 and nothing more until a new route is set. When that
   happens within 20 s of our request, guidance is asked for again (Stop 0x5203, Start 0x5200) 0.5 s, 3 s and 15 s after it, while the
   state stays 0. The first two are within the KOMBI's 5 s gap, so an answer keeps the arrow and the song never comes up. Whether the
   iPhone answers is not known yet: the log shows it. An arrival (state 2, or the destination 300 m or less away) is left alone. */
static u32 rr_start_ms, rr_drop_ms, rr_tries;
static int rr_dropped;
static void rr_state(u32 old_rs, u32 rs) { /* under st_lock, after a 0x5201 */
  if (rs == 0 && old_rs == 1 && rr_start_ms && rg_now_ms() - rr_start_ms < 20000 && !(st.dist && st.dist <= 300)) {
    rr_dropped = 1;
    rr_drop_ms = rg_now_ms();
    rr_tries = 0;
  } else if (rs != 0) {
    if (rr_dropped && rr_tries) {
      char b[96];
      snprintf(b, sizeof b, "rghook: 1.4.7 route state %u, %u ms after the route was dropped (asked again %u times)\n", rs,
               rg_now_ms() - rr_drop_ms, rr_tries);
      log_text(b);
    }
    rr_dropped = 0;
  }
}

static void log_mid(const char *dir, u32 mid, u32 ml, const u8 *msg);
static int ident_ok, auth_ok; /* see packet_done */

/* ---------------- CPA Refine 1.3.2_Test: the album cover for the safe-drive HUD widget ----------------
   The iPhone sends the cover of the song playing on a file transfer session (1.2.3_Test, the car 2026-12-17: JPEG 500 - 600 px,
   asked for by mm-ipod's own StartNowPlayingUpdates). The link SYN lists the sessions (id, type 1 = file transfer); a transfer's
   datagrams ([0] transfer id, [1] control: 0x04 setup with the size, 0x80 first / 0x40 last data) are put together, and a complete
   JPEG / PNG goes to RG_COVER (RAM) with its transfer id (np_cover_done), so the widget shows it only for the song that named that
   id (NowPlayingUpdate attribute 26). Nothing is sent or changed; one log line a cover.
   1.3.4_Test (the car, 2026-12-20): a new song names two covers, the first (smaller, 66 - 76 KB) about 1 s after the title and a
   second (larger) about 2 s after; 1.3.3 kept only the id named last, so the first was thrown away when the second id came and the
   picture waited for the second. Now every id named since the song's title counts: the song's first picture goes to RG_COVER, its
   second to RG_COVER2 (the widget decodes that one only if the first fails, the owner's choice), more are not used. */
#define kArtMax (512u * 1024u) /* 1.3.5_Test: 512 KB (200 KB cut a Melon cover of more than 200 KB, the car 2026-12-20) */
static int ft_sess = -1;
/* the sessions a SYN lists: 10 bytes of link parameters, then 3 bytes a session (id, type, version) */
static void np_syn(const u8 *pk, u32 ln, const char *dir) {
  int ft = -1;
  for (u32 s = 9 + 10; s + 3 <= ln - 1; s += 3)
    if (pk[s + 1] == 1 && ft < 0)
      ft = pk[s];
  if (dir[0] == 'o') {
    ft_sess = ft;
    char b[120];
    snprintf(b, sizeof b, "rghook: 1.3.2 file transfer session %d (%s)\n", ft, ft >= 0 ? "the album cover can come" : "none: no cover");
    log_text(b);
  }
}
static struct {
  u32 len, want, active, covers, over; /* over (1.3.5_Test): more came than the buffer holds: the picture is cut, not used */
  int id;
  u8 buf[kArtMax];
} ft;
#define RG_COVER "/dev/shmem/carplaymenu-cover.img"
#define RG_COVER2 "/dev/shmem/carplaymenu-cover2.img" /* 1.3.4_Test: the song's second picture (used if the first fails) */
static const char *np_cover_done(int id, const u8 *b, u32 n);
static void np_art_end(const char *why) {
  if (!ft.len)
    return;
  int whole = !ft.over && (!strcmp(why, "complete") || !strcmp(why, "size reached"));
  if (ft.over)
    why = "too big, cut";
  const char *use = whole ? np_cover_done(ft.id, ft.buf, ft.len) : "not used";
  if (ft.covers < 20) { /* the first 20 a session */
    ft.covers++;
    char b[160];
    snprintf(b, sizeof b, "rghook: 1.3.2 cover transfer %d: %u bytes (%s): %s\n", ft.id, ft.len, why, use);
    log_text(b);
  }
  ft.len = ft.want = ft.active = ft.over = 0;
}
static void np_ft_in(const u8 *d, u32 n, u32 seq) {
  static int last_seq = -1;
  if (n < 2)
    return;
  if ((int)seq == last_seq)
    return; /* a retransmission */
  last_seq = (int)seq;
  u32 ctl = d[1];
  const u8 *p = d + 2;
  u32 pn = n - 2;
  int pic = pn >= 3 && ((p[0] == 0xff && p[1] == 0xd8) || (pn >= 4 && p[0] == 0x89 && p[1] == 'P' && p[2] == 'N'));
  if (ctl == 0x04 && pn >= 8) { /* setup: the file's size (u64) */
    if (ft.active)
      np_art_end("cut by the next setup");
    ft.want = (u32)p[4] << 24 | (u32)p[5] << 16 | (u32)p[6] << 8 | p[7];
    ft.id = d[0];
    return;
  }
  if ((ctl & 0x80) || (pic && !ft.active)) { /* the first data */
    if (ft.active)
      np_art_end("cut by the next transfer");
    ft.active = 1;
    ft.id = d[0];
    ft.len = 0;
    ft.over = ft.want > kArtMax; /* 1.3.5_Test: announced bigger than the buffer */
  }
  if (!ft.active || (int)d[0] != ft.id || (ctl >= 0x01 && ctl <= 0x07)) /* not a picture's data, or a command */
    return;
  u32 room = kArtMax - ft.len, m = pn < room ? pn : room;
  if (m < pn)
    ft.over = 1;
  memcpy(ft.buf + ft.len, p, m);
  ft.len += m;
  if (ctl & 0x40)
    np_art_end("complete");
  else if (ft.want && ft.len >= ft.want)
    np_art_end("size reached");
  else if (ft.len >= kArtMax)
    np_art_end("too big, cut");
}
static u8 out_buf[70000];
/* Packets the driver writes in pieces (1.3.1). Until then a packet whose header and rest came in different write() calls went out
   with the driver's own sequence number once StartRouteGuidanceUpdates had been injected: the phone took it for the previous packet
   again and dropped it, and the driver resent it the same way.
     out_left   the rest of a packet whose header an earlier write() carried (renumbered there): copied as it is
     out_hold   a header cut by the end of a write() (fewer than 9 bytes): kept and sent with the next one, which carries its rest */
static u32 out_left, out_hold_len;
static u8 out_hold[16], out_in[70000 + 16];
long write(int fd, const void *pv, size_t n) {
  init();
  const u8 *p = (const u8 *)pv;
  if (transport_fd < 0 && getenv("RGHOOK_DEV") == 0 && n >= 2 && p[0] == 0xff && (p[1] == 0x5a || p[1] == 0x55)) {
    transport_fd = fd;
    char b[64];
    snprintf(b, sizeof b, "transport fd %d\n", fd);
    log_text(b);
    restart_watch_once();
  }
  if (fd != transport_fd || n == 0)
    return r_write(fd, pv, n);
  if (n > sizeof out_buf - 2048) { /* not seen: as it is (after a header kept from the last write) */
    lock();
    if (out_hold_len)
      r_write(fd, out_hold, out_hold_len);
    out_left = out_hold_len = 0;
    unlock();
    return r_write(fd, pv, n);
  }
  lock();
  u32 left0 = out_left, hold0 = out_hold_len, m = (u32)n;
  u8 hold_was[sizeof out_hold];
  memcpy(hold_was, out_hold, hold0);
  if (hold0) { /* the header kept from the last write() first */
    memcpy(out_in, out_hold, hold0);
    memcpy(out_in + hold0, p, n);
    p = out_in;
    m += hold0;
    out_hold_len = 0;
  }
  u32 i = 0, o = 0;
  if (out_left) {
    i = o = m < out_left ? m : out_left;
    memcpy(out_buf, p, i);
    out_left -= i;
  }
  while (i < m) {
    if (p[i] == 0xff && i + 9 > m && (i + 1 == m || p[i + 1] == 0x5a)) { /* a header cut by the end of this write */
      out_hold_len = m - i;
      memcpy(out_hold, p + i, out_hold_len);
      break;
    }
    if (i + 9 <= m && p[i] == 0xff && p[i + 1] == 0x5a && checksum(p + i, 8) == p[i + 8]) {
      u32 ln = be16(p + i + 2);
      if (ln < 9) {
        memcpy(out_buf + o, p + i, m - i);
        o += m - i;
        break;
      }
      if (i + ln > m) { /* continued in the next write(): the header is renumbered now, the rest goes as it is */
        u8 *pk = out_buf + o;
        memcpy(pk, p + i, m - i);
        if (pk[4] & SYN) {
          delta = 0;
          injected = 0;
          ident_ok = auth_ok = 0;
        } else {
          pk[5] = (u8)(pk[5] + delta);
          if (ln > 9)
            last_out_seq = pk[5];
          pk[8] = checksum(pk, 8);
        }
        if (ln > 9 + 6 && (int)pk[7] == ctl_sess && m - i >= 15 && pk[9] == 0x40 && pk[10] == 0x40 && be16(pk + 13) == 0x1D01)
          log_text("IdentificationInformation written in pieces: not patched (no route guidance this session)\n");
        out_left = ln - (m - i);
        o += m - i;
        break;
      }
      u8 *pk = out_buf + o;
      memcpy(pk, p + i, ln);
      u32 nl = ln;
      if (pk[4] & SYN) {
        delta = 0;
        injected = 0;
        ctl_sess = -1;
        ident_ok = auth_ok = 0;
        for (u32 q = 9 + 10; q + 3 <= ln - 1; q += 3)
          if (pk[q + 1] == 0 && ctl_sess < 0)
            ctl_sess = pk[q];
        char b[64];
        snprintf(b, sizeof b, "link SYN, control session %d\n", ctl_sess);
        log_text(b);
        np_syn(pk, ln, "out"); /* CPA Refine 1.3.2_Test: the file transfer session (the album cover) */
      } else {
        if (ln > 9 + 6 && (int)pk[7] == ctl_sess && pk[9] == 0x40 && pk[10] == 0x40 && be16(pk + 13) == 0x1D01) {
          static u8 mb[8192];
          u32 ml = be16(pk + 11);
          if (ml > ln - 10)
            ml = ln - 10;
          u32 nm = patch_ident(pk + 9, ml, mb);
          memcpy(pk + 9, mb, nm);
          nl = 9 + nm + 1;
          char b[96];
          snprintf(b, sizeof b, "IdentificationInformation patched %u -> %u bytes\n", ml, nm);
          log_text(b);
        }
        if (ln > 9 + 6 && (int)pk[7] == ctl_sess && pk[9] == 0x40 && pk[10] == 0x40)
          log_mid("out", be16(pk + 13), be16(pk + 11), pk + 9);
        pk[5] = (u8)(pk[5] + delta);
        if (nl > 9)
          last_out_seq = pk[5];
        fix_packet(pk, nl);
      }
      o += nl;
      i += ln;
    } else {
      out_buf[o++] = p[i++];
    }
  }
  if (!o) { /* all of it kept (a header's first bytes): it goes with the next write */
    unlock();
    return (long)n;
  }
  long r = r_write(fd, out_buf, o);
  if (r <= 0) { /* nothing went out: the driver writes the same bytes again */
    out_left = left0;
    out_hold_len = hold0;
    memcpy(out_hold, hold_was, hold0);
  } else if ((u32)r < o) {
    /* A short write (the transport's buffer full, a non-blocking descriptor): the renumbered bytes are only here, so they are
       finished here (up to ~1 s); handing the count back would have the driver resend its own, unrenumbered bytes. Until 1.3.1 the
       rest was dropped and the phone got a cut packet. */
    u32 w = (u32)r;
    for (int tries = 0; w < o && tries < 500; tries++) {
      long k = r_write(fd, out_buf + w, o - w);
      if (k > 0)
        w += (u32)k;
      else
        usleep(2000);
    }
    if (w < o)
      log_text("write: transport stalled, part of a packet not sent\n");
  }
  unlock();
  return r <= 0 ? r : (long)n;
}

/* Incoming bytes go to the driver in the same read() (its BT transport waits for the device's "data available" notification:
   bytes kept here would only be delivered with the next packet). Packet headers are rewritten in place. Only the start of a packet
   that cannot be decided yet is held back (held_buf; the rest of that packet is on its way, so the descriptor becomes readable
   again): a header split across reads (2 or 9 bytes), a control packet's first 15 bytes (its message id), a route guidance packet
   until it is whole (replaced as a whole, unit_need). Held bytes always go out first: when they do not fit the driver's buffer with
   anything after them, read() completes them in held_buf (1.3.1; before, new bytes overtook them and the driver got the stream out
   of order). Payload bytes are copied aside (pkt_buf) to decode the control message once the packet is complete. */
static u8 held_buf[16384], stage_buf[16384], pkt_buf[70000], hdr[9];
static u32 held_len, pkt_left, pkt_buf_len, pkt_len;
static int pkt_ctl;
/* decided bytes that did not fit a driver buffer of fewer than 16 bytes (the substitute is 16): the next read() returns them */
static u8 ready_buf[64];
static u32 ready_len;
/* The 2017 driver leaks the receive buffer of every message it does not know ("Invalid packet"): after ~20 route guidance
   messages it stops reading the link. Route guidance packets are therefore decoded here and handed to the driver as a minimal
   message it subscribed to and handles normally (default: an empty PowerUpdate 0xAE01; $RGHOOK_SUBST, hex, changes it).
   Same sequence number, so the driver acknowledges it and the link numbering is untouched. */
static u32 subst_id(void) {
  static u32 v;
  if (!v) {
    const char *s = getenv("RGHOOK_SUBST");
    v = 0xAE01;
    if (s) {
      u32 x = 0;
      for (; *s; s++) {
        int c = *s;
        int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0)
          break;
        x = x << 4 | (u32)d;
      }
      if (x)
        v = x;
    }
  }
  return v;
}
static int is_rg(u32 mid) {
  return mid == 0x5201 || mid == 0x5202 || mid == 0x5204;
}
/* With debug_log, every control message in both directions goes to the log: its time (mm-ipod's monotonic clock, as hud.h's lines),
   direction, id and length. Until v1.8 only the first 400 of a session (a wireless session filled them in about 72 s before any
   route, 2026-12-08). v1.8.01 (the owner, 2026-12-09): all of them, at most kMidMax bytes of these lines a session (10 MB, about 12
   hours at the 2026-12-08 rate); then these lines stop with one line saying so, the rest of the log goes on. The first 3 messages of
   each id carry their first 64 bytes (from the 40 40 start), to tell what an unknown id is. */
#define kMidMax (10ul << 20)
static unsigned long mid_bytes;
static u32 mid_seen[256], mid_cnt[256], mid_n;
static void log_mid(const char *dir, u32 mid, u32 ml, const u8 *msg) {
  if (!rg_debug_log() || mid_bytes >= kMidMax)
    return;
  u32 k = 0;
  while (k < mid_n && (mid_seen[k] != (mid | (dir[0] == 'o' ? 0x10000u : 0))))
    k++;
  if (k == mid_n && mid_n < 256)
    mid_seen[mid_n++] = mid | (dir[0] == 'o' ? 0x10000u : 0);
  u32 shown = k < 256 ? mid_cnt[k]++ : 3;
  char b[300];
  u32 t = rg_now_ms();
  int n = snprintf(b, sizeof b, "%u.%03u iap2 %s %04x len %u", t / 1000, t % 1000, dir, mid, ml);
  if (shown < 3 && msg && n > 0) {
    u32 m = ml < 64 ? ml : 64;
    n += snprintf(b + n, sizeof b - (u32)n, ":");
    for (u32 i = 0; i < m && n > 0 && (u32)n + 4 < sizeof b; i++)
      n += snprintf(b + n, sizeof b - (u32)n, " %02x", msg[i]);
  }
  if (n <= 0 || (u32)n + 2 > sizeof b)
    return;
  b[n++] = '\n';
  b[n] = 0;
  /* v1.8.02 (the owner, 2026-12-09): NowPlayingUpdate (0x5001) whole, to find the song's title and artist (the many 18-byte ones,
     the playback position by their size, stay one line), at most 2000 of them a session, 100 bytes a line */
  static u32 np_lines;
  if (mid == 0x5001 && dir[0] == 'i' && ml != 18 && msg && np_lines < 2000) {
    np_lines++;
    u32 m = ml < 1200 ? ml : 1200;
    for (u32 o = 0; o < m; o += 100) {
      char c[360];
      int q = snprintf(c, sizeof c, "%u.%03u iap2 5001 bytes %u-%u:", t / 1000, t % 1000, o, (o + 100 < m ? o + 100 : m) - 1);
      for (u32 i = o; i < m && i < o + 100 && q > 0 && (u32)q + 4 < sizeof c; i++)
        q += snprintf(c + q, sizeof c - (u32)q, " %02x", msg[i]);
      if (q > 0 && (u32)q + 2 < sizeof c) {
        c[q++] = '\n';
        c[q] = 0;
        mid_bytes += (unsigned long)q;
        log_text(c);
      }
    }
  }
  mid_bytes += (unsigned long)n;
  if (mid_bytes >= kMidMax) {
    log_text("rghook: v1.8.01: iAP2 message lines full (10 MB this session): no more of them, the rest of the log goes on\n");
    return;
  }
  log_text(b);
}
/* v1.8.03 (the owner, 2026-12-09): the song now playing, for hud.h's "Song title on change" (the street line for 5 s). NowPlayingUpdate
   (0x5001): parameter 0 the MediaItem attributes, inside it 1 the title and 12 the artist (UTF-8, NUL-terminated; 2026-12-09 log:
   9 songs). Only the fields that changed come (the artist left out when it stays the same), so the last of each is kept. A new
   title or artist counts as a change (np.seq); the first song of the session (playing when CarPlay connects) and the same song
   again (paused and played, or a stop's empty title in between) do not. hud.h takes it with rg_song() (librghook-most: the same
   process). */
static void copy_z(char *d, u32 cap, const char *s);
static struct {
  char title[128], artist[128];   /* the last ones sent (the title may be "" after a stop) */
  char ktitle[128], kartist[128]; /* the last song with a title, as counted */
  u32 seq, known;
} np;
static void np_str(char *d, u32 cap, const u8 *s, u32 n) {
  cpstr(d, cap, s, n);
}
/* CPA Refine 1.3.2_Test: the rest of NowPlayingUpdate for the widget's progress bar and cover (1.2.3_Test read them in the car).
   MediaItem attributes (parameter 0): 4 the length in ms (u32), 26 the cover's file transfer id (u8); PlaybackAttributes
   (parameter 1): 0 the status (0 stopped, 1 playing, 2 paused, 3 / 4 seeking), 1 the position in ms (u32). Only what changed comes,
   so the last of each is kept. */
static u32 np_u32(const u8 *b, u32 n) {
  u32 v = 0;
  for (u32 i = 0; i < n && i < 4; i++)
    v = v << 8 | b[i];
  return v;
}
static struct {          /* what the HUD widget shows (rg_np_get), under st_lock */
  u32 dur, pos, pos_at, status, pos_known, cover_seq;
  int art_id, cover_id;  /* the song's cover transfer id named last (-1 none yet); the id of the picture in RG_COVER (-1 none) */
  /* 1.3.4_Test: the song's number (a title starts the next), the cover ids it named (up to 4), and which song the pictures in
     RG_COVER / RG_COVER2 belong to (0 none) */
  u32 song, cover_song, cover2_song, cover2_seq, nids;
  int ids[4];
  /* 1.3.6_Test: the album last named is not empty; the song goes on with the cover of the song before (same album) */
  u32 album, kept;
} npw = { 0, 0, 0, 0, 0, 0, -1, -1, 1, 0, 0, 0, 0, { -1, -1, -1, -1 }, 0, 0 };
static const char *np_cover_done(int id, const u8 *b, u32 n) {
  int pic = n >= 3 && ((b[0] == 0xff && b[1] == 0xd8) || (n >= 4 && b[0] == 0x89 && b[1] == 'P' && b[2] == 'N'));
  if (!pic)
    return "not a JPEG / PNG: not used";
  st_lock();
  int named = 0;
  for (u32 i = 0; i < npw.nids; i++)
    if (npw.ids[i] == id)
      named = 1;
  int slot = !named ? 0 : npw.cover_song != npw.song ? 1 : npw.cover2_song != npw.song ? 2 : 0;
  u32 song = npw.song;
  st_unlock();
  if (!slot)
    return named ? "the song's third: not used" : "not named by this song: not used";
  const char *cp = getenv(slot == 1 ? "RGHOOK_COVER" : "RGHOOK_COVER2"); /* tests */
  int fd = r_open(cp ? cp : slot == 1 ? RG_COVER : RG_COVER2, 0x301 /* O_WRONLY | O_CREAT | O_TRUNC */, 0644);
  if (fd < 0)
    return "not written";
  int ok = r_write(fd, b, n) == (long)n;
  r_close(fd);
  if (!ok)
    return "not written";
  st_lock();
  if (npw.song == song) { /* still the same song */
    if (slot == 1) {
      npw.cover_id = id;
      npw.cover_song = song;
      npw.cover_seq++;
    } else {
      npw.cover2_song = song;
      npw.cover2_seq++;
    }
  }
  st_unlock();
  return slot == 1 ? "the song's first: shown" : "the song's second: kept in case the first fails";
}
static void np_play(const u8 *p, u32 n) {
  int art = -1, status = -1, new_title = 0, album = -1; /* album: -1 not named, 0 empty, 1 a name */
  u32 pos = 0, dur = 0, have_pos = 0, have_dur = 0;
  for (u32 i = 0; i + 4 <= n;) {
    u32 ln = be16(p + i), id = be16(p + i + 2);
    if (ln < 4 || i + ln > n)
      break;
    const u8 *g = p + i + 4;
    u32 gn = ln - 4;
    for (u32 j = 0; (id == 0 || id == 1) && j + 4 <= gn;) {
      u32 l2 = be16(g + j), id2 = be16(g + j + 2);
      if (l2 < 4 || j + l2 > gn)
        break;
      const u8 *v = g + j + 4;
      u32 vn = l2 - 4;
      if (id == 0) {
        if (id2 == 4 && vn >= 4)
          dur = np_u32(v, 4), have_dur = 1;
        else if (id2 == 26 && vn >= 1)
          art = v[0];
        else if (id2 == 1)
          new_title = 1;
        else if (id2 == 6)
          album = vn >= 1 && v[0] != 0;
      } else {
        if (id2 == 0 && vn >= 1)
          status = v[0];
        else if (id2 == 1 && vn >= 4)
          pos = np_u32(v, 4), have_pos = 1;
      }
      j += l2;
    }
    i += ln;
  }
  u32 t = rg_now_ms();
  st_lock();
  /* 1.3.6_Test (the car, 2026-12-22): only what changed comes, so the next song of the same album names neither its album nor a cover
     id: the cover of the song before stays (until 1.3.5 it was cleared and the widget waited 3 s for one that never came). A new
     cover id after all (a song with a picture of its own in the album) starts afresh: the kept cover is not the song's. */
  int keep = new_title && album < 0 && art < 0 && npw.album;
  if (album >= 0)
    npw.album = (u32)album;
  if (keep)
    npw.kept = 1;
  int fresh = npw.kept && art >= 0; /* named after a kept cover */
  for (u32 i = 0; fresh && i < npw.nids; i++)
    if (npw.ids[i] == art)
      fresh = 0; /* the kept cover's own id again */
  if ((new_title && !keep) || fresh) {
    npw.kept = 0;
    npw.art_id = -1; /* a new song: its cover id comes with it or right after (2026-12-17: in the next message) */
    npw.song++;      /* 1.3.4_Test: the ids it names from now on, the pictures for them */
    npw.nids = 0;
  }
  if (art >= 0) {
    npw.art_id = art;
    int seen = 0;
    for (u32 i = 0; i < npw.nids; i++)
      if (npw.ids[i] == art)
        seen = 1;
    if (!seen && npw.nids < 4)
      npw.ids[npw.nids++] = art;
  }
  if (have_dur)
    npw.dur = dur;
  if (status >= 0)
    npw.status = (u32)status;
  if (have_pos)
    npw.pos = pos, npw.pos_at = t, npw.pos_known = 1;
  st_unlock();
}
static void on_np(const u8 *p, u32 n) {
  int got = 0;
  np_play(p, n); /* CPA Refine 1.3.2_Test: length, position, status, cover id */
  st_lock();
  for (u32 i = 0; i + 4 <= n;) {
    u32 ln = be16(p + i), id = be16(p + i + 2);
    if (ln < 4 || i + ln > n)
      break;
    if (id == 0) { /* MediaItem attributes */
      const u8 *g = p + i + 4;
      u32 gn = ln - 4;
      for (u32 j = 0; j + 4 <= gn;) {
        u32 l2 = be16(g + j), id2 = be16(g + j + 2);
        if (l2 < 4 || j + l2 > gn)
          break;
        if (id2 == 1) {
          np_str(np.title, sizeof np.title, g + j + 4, l2 - 4);
          got = 1;
        } else if (id2 == 12) {
          np_str(np.artist, sizeof np.artist, g + j + 4, l2 - 4);
          got = 1;
        }
        j += l2;
      }
    }
    i += ln;
  }
  int changed = 0, first = 0;
  if (got && np.title[0]) {
    int same = 1;
    for (u32 k = 0; same && k < sizeof np.title; k++) {
      if (np.title[k] != np.ktitle[k])
        same = 0;
      if (!np.title[k])
        break;
    }
    for (u32 k = 0; same && k < sizeof np.artist; k++) {
      if (np.artist[k] != np.kartist[k])
        same = 0;
      if (!np.artist[k])
        break;
    }
    if (!same) {
      copy_z(np.ktitle, sizeof np.ktitle, np.title);
      copy_z(np.kartist, sizeof np.kartist, np.artist);
      if (np.known)
        np.seq++, changed = 1;
      else
        first = 1;
      np.known = 1;
    }
  }
  st_unlock();
  if (changed || first) {
    char b[320];
    snprintf(b, sizeof b, "rghook: v1.8.03 song %s: \"%s\" by \"%s\"\n", first ? "at the start (not shown)" : "changed", np.ktitle,
             np.kartist);
    log_text(b);
  }
}
/* CPA Refine 1.3.2_Test: the now-playing state for the HUD widget (rgkombi.cpp writes it to the widget's state file) */
int rg_np_get(struct rg_np *o) {
  st_lock();
  copy_z(o->title, sizeof o->title, np.ktitle);
  copy_z(o->artist, sizeof o->artist, np.kartist);
  o->dur = npw.dur;
  o->pos = npw.pos;
  o->pos_at = npw.pos_at;
  o->pos_known = npw.pos_known;
  o->status = npw.status;
  o->art_id = npw.art_id;
  o->cover_id = npw.cover_id;
  o->cover_seq = npw.cover_seq;
  o->cover = npw.cover_song == npw.song ? (int)npw.cover_seq : -1;    /* 1.3.4_Test */
  o->cover2 = npw.cover2_song == npw.song ? (int)npw.cover2_seq : -1;
  o->seq = np.seq;
  int known = np.known != 0;
  st_unlock();
  return known;
}
int rg_song(char *title, char *artist, unsigned cap, unsigned *seq) {
  st_lock();
  copy_z(title, cap, np.ktitle);
  copy_z(artist, cap, np.kartist);
  *seq = np.seq;
  st_unlock();
  return np.known != 0;
}
static void rr_tick(void) { /* the reading thread, after every packet: the song's position comes about twice a second */
  static const u32 at[] = { 500, 3000, 15000 };
  if (!rr_dropped || !injected || rr_tries >= 3 || rg_now_ms() - rr_drop_ms < at[rr_tries])
    return;
  lock();
  if (!out_left && !out_hold_len) { /* not between the pieces of a driver packet */
    u8 m[16];
    u32 k = 6;
    k += tlv16(m + k, 0, RG_COMP_ID);
    if (inject_msg(m, k, 0x5203) && inject_start()) { /* 1.4.8_Test: not sent = not a try, again with the next packet */
      rr_tries++;
      log_text("rghook: 1.4.7 the route was dropped just after the connection: guidance asked for again\n");
    }
  }
  unlock();
}
/* StartRouteGuidanceUpdates waits for both IdentificationAccepted (0x1D02) and AuthenticationSucceeded (0xAA05): a real iPhone (2026-11-11,
   MINI F54, wireless) identifies first and authenticates afterwards, and ignored the request sent between the two (no reply at all). */
static void packet_done(void) {
  int accepted = 0;
  /* CPA Refine 1.3.2_Test: the iPhone's SYN (its sessions) and the file transfer session's packets (the album cover) */
  if (hdr[4] & SYN) {
    static u8 syn[9 + 64];
    u32 k = pkt_buf_len < 64 ? pkt_buf_len : 64;
    memcpy(syn, hdr, 9);
    memcpy(syn + 9, pkt_buf, k);
    if (k > 1)
      np_syn(syn, 9 + k, "in");
  } else if (ft_sess >= 0 && (int)hdr[7] == ft_sess && pkt_buf_len > 1)
    np_ft_in(pkt_buf, pkt_buf_len - 1, hdr[5]);
  if (pkt_ctl && pkt_buf_len >= 7 && pkt_buf[0] == 0x40 && pkt_buf[1] == 0x40) {
    u32 mid = be16(pkt_buf + 4), ml = be16(pkt_buf + 2);
    if (ml > pkt_buf_len - 1)
      ml = pkt_buf_len - 1;
    log_mid("in ", mid, ml, pkt_buf);
    if (mid == 0x1D02) {
      ident_ok = 1;
      log_text("IdentificationAccepted\n");
    } else if (mid == 0xAA05) {
      auth_ok = 1;
      log_text("AuthenticationSucceeded\n");
    } else if (mid == 0xAA06)
      log_text("AuthenticationFailed\n");
    else if (mid == 0x1D03)
      log_text("IdentificationRejected\n");
    else if ((mid == 0x5201 || mid == 0x5202 || mid == 0x5204) && ml >= 6)
      on_rg(mid, pkt_buf + 6, ml - 6);
    else if (mid == 0x5001 && ml > 6) {
      on_np(pkt_buf + 6, ml - 6);
#ifdef RGHOOK_KOMBI
      kick(); /* CPA Refine 1.1.0: the KOMBI worker also shows the song without a route, so it starts with the first song too */
#endif
    }
  }
  accepted = ident_ok && auth_ok;
  if (accepted && !injected) {
    lock();
    if (!out_left && !out_hold_len) { /* not between the pieces of a driver packet: tried again with the next message */
      if (inject_start()) {
        rr_start_ms = rg_now_ms();
        if (!rr_start_ms)
          rr_start_ms = 1;
        rr_dropped = 0;
      }
    }
    unlock();
#ifdef RGHOOK_MOST
    /* The MOST client starts with the CarPlay session, not with the first route message: its loop also takes the HUD test channel
       (hud-probe, tools/hud_probe.sh) and "HUD debug log", which in a HUD-only install had no client while no route guided. */
    rgh_kick();
#endif
  }
  if (accepted)
    rr_tick();
#ifdef RGHOOK_KOMBI
  if (accepted)
    rgk_kick(); /* CPA Refine 1.3.2_Test (NEXTHUD's way): the KOMBI worker from the session start, so the widget's state file is there
                   with no route too (once; atomic) */
#endif
}
/* How many bytes of the packet starting at p (p[0] == 0xff, n bytes there) scan_in needs before it can hand it on: 2 (is it ff 5a?),
   the 9-byte header, 15 for a control packet's message id, all of a route guidance packet (replaced as a whole); 0 = the n bytes
   decide it. A route guidance packet longer than held_buf cannot be held: it goes on as it is (scan_in). */
static u32 unit_need(const u8 *p, u32 n) {
  if (n < 2)
    return 2;
  if (p[1] != 0x5a)
    return 0;
  if (n < 9)
    return 9;
  u32 ln = be16(p + 2);
  if (checksum(p, 8) != p[8] || ln < 9 + 6 + 1 || (int)p[7] != ctl_sess || (p[4] & SYN))
    return 0;
  if (n < 15)
    return 15;
  if (p[9] != 0x40 || p[10] != 0x40 || !is_rg(be16(p + 13)))
    return 0;
  return n < ln ? ln : 0;
}
static u32 scan_in(u8 *b,
                   u32 n) { /* returns how many bytes to hand to the driver (the rest is an incomplete packet start kept in held_buf) */
  u32 i = 0;
  while (i < n) {
    if (pkt_left) {
      u32 m = n - i < pkt_left ? n - i : pkt_left;
      if (pkt_buf_len + m <= sizeof pkt_buf) {
        memcpy(pkt_buf + pkt_buf_len, b + i, m);
        pkt_buf_len += m;
      }
      pkt_left -= m;
      i += m;
      if (!pkt_left)
        packet_done();
      continue;
    }
    if (b[i] != 0xff) {
      i++;
      continue;
    }
    u32 need = unit_need(b + i, n - i);
    if (need && need <= sizeof held_buf) { /* the rest is on its way: keep this start until it can be decided */
      held_len = n - i;
      memcpy(held_buf, b + i, held_len);
      return i;
    }
    if (b[i + 1] != 0x5a || checksum(b + i, 8) != b[i + 8] || be16(b + i + 2) < 9) {
      i++;
      continue;
    }
    u8 *pk = b + i;
    u32 ln = be16(pk + 2);
    int ctl = (int)pk[7] == ctl_sess && !(pk[4] & SYN) && ln > 9;
    if (ctl && ln >= 9 + 6 + 1 && i + ln <= n && pk[9] == 0x40 && pk[10] == 0x40 && is_rg(be16(pk + 13))) {
      /* a whole route guidance packet (one longer than held_buf that arrived in pieces goes on as it is, below) */
      u32 mid = be16(pk + 13), ml = be16(pk + 11);
      if (ml > ln - 10)
        ml = ln - 10;
      if (ml >= 6)
        on_rg(mid, pk + 15, ml - 6);
      if (delta)
        pk[6] = (u8)(pk[6] - delta);
      last_in_seq = pk[5];
      wbe16(pk + 9 + 2, 6);
      wbe16(pk + 9 + 4, subst_id());
      fix_packet(pk, 16); /* -> 40 40 00 06 <subst>, 16-byte packet */
      memmove(pk + 16, pk + ln, n - (i + ln));
      n -= ln - 16;
      i += 16;
      continue;
    }
    if (!(pk[4] & SYN)) {
      if (delta) {
        pk[6] = (u8)(pk[6] - delta);
        pk[8] = checksum(pk, 8);
      } /* acknowledgement of our renumbered packets -> driver's numbering */
      if (ln > 9)
        last_in_seq = pk[5];
    }
    pkt_ctl = ctl;
    pkt_buf_len = 0;
    pkt_left = ln > 9 ? ln - 9 : 0;
    memcpy(hdr, pk, 9);
    i += 9;
  }
  return n;
}
/* The route guidance state belongs to one iPhone session: a new mm-ipod (Connectivity restarts it for every session) starts without
   the previous file, so the HUD (src/hud.h) never keeps an old route; within a session the iPhone ends a route itself
   (RouteGuidanceUpdate state 2 Arrived / 0 NoRouteSet). close() is not hooked: mm-ipod calls it while the libraries are still loading,
   before libc can be looked up (it crashed). */
static void rg_clear(void) {
  const char *p = getenv("RGHOOK_PPS");
  st_lock();
  memset(&st, 0, sizeof st);
#ifdef RGHOOK_KOMBI
  kl_boundary(0, 0, 1);
#endif
  st_unlock();
  r_unlink(p ? p : RG_PPS);
  if (!p)
    r_unlink(RG_PPS_OLD); /* an older librghook's, on the disk */
}

/* ---------------- for the KOMBI sender (rgview.h) ---------------- */
static void copy_z(char *d, u32 cap, const char *s) {
  u32 k = 0;
  while (s[k] && k + 1 < cap) {
    d[k] = s[k];
    k++;
  }
  d[k] = 0;
}
/* CPA Refine 1.1.3: a "road name" that is only a distance ("14m", "1.2 km", "300 ft"): an app sends its first maneuver's distance
   there (car 2026-12-16 21:50, the street line showed "14m"); it is taken as no name, so the current road is shown */
static int road_is_dist(const char *s) {
  int digits = 0;
  while (*s == ' ')
    s++;
  while ((*s >= '0' && *s <= '9') || ((*s == '.' || *s == ',') && digits)) {
    if (*s >= '0' && *s <= '9')
      digits++;
    s++;
  }
  if (!digits)
    return 0;
  while (*s == ' ')
    s++;
  if ((s[0] == 'k' && s[1] == 'm') || (s[0] == 'm' && s[1] == 'i') || (s[0] == 'f' && s[1] == 't') || (s[0] == 'y' && s[1] == 'd'))
    s += 2;
  else if (s[0] == 'm')
    s += 1;
  else
    return 0;
  while (*s == ' ')
    s++;
  return *s == 0;
}

int rg_view_get(struct rg_view *v) {
  init();
  memset(v, 0, sizeof *v);
  st_lock();
  int have = st.has_cur;
  u32 rs = st.route_state;
  v->rs = rs;
#ifdef RGHOOK_KOMBI
  const int gs = rg_g_series();
  v->lane_epoch = gs ? kl.epoch : 0;
  if (gs) { v->fr_update_seq = kl.fr_update_seq; v->fr_update_ms = kl.fr_update_ms; }
#endif
  v->hold = rs == 3 || rs == 4;
  if (have) {
    u32 dist, cur = cur_view(&dist, v->dist_s, sizeof v->dist_s); /* the start marker skipped as in publish() */
    const struct rgs_man *M = man_get(cur);
    v->active = rs == 1 || rs == 5 || rs == 6;
    v->index = cur;
    v->known = M->used != 0;
    v->type = M->type;
    v->side = M->side;
    v->angle = M->exit_angle;
    if (M->exit[0])
      copy_z(v->exitno, sizeof v->exitno, M->exit);
    else
      exit_no(M->desc, v->exitno, sizeof v->exitno);
    const int named = M->road[0] && !road_is_dist(M->road); /* CPA Refine 1.1.3: "14m" as the road is no road */
    v->roadfb = named ? 0 : 1;
    v->dist = dist;
    v->units = st.dist_units;
    copy_z(v->road, sizeof v->road, named ? M->road : st.road);
    if (st.has_lane_idx) { /* the lanes the iPhone shows now (or held: 1.5.5), as publish() writes them */
#ifdef RGHOOK_KOMBI
      /* G series: the iPhone's own set only (kombi.h keeps the last row shown); when a start marker is skipped, wait for the
         phone to name the real maneuver. Else as publish() (1.5.5's hold) */
      const struct rgs_lanes *S =
          !gs ? lanes_shown(cur, dist)
              : rs != 5 && rs != 2 && cur == st.cur_idx && !kl.need_ref && !kl.blocked && (!st.has_lane_show || st.lane_show)
                    ? lanes_get(st.lane_idx)
                    : 0;
#else
      const struct rgs_lanes *S = lanes_shown(cur, dist);
#endif
      v->lane_index = st.lane_idx;
#ifdef RGHOOK_KOMBI
      if (gs && kl.lp_ref_ms && kl.lp_ref_cur == cur && kl.lp_ref_idx == st.lane_idx) {
        u32 lp_view_now=rg_now_ms();
        if (lp_view_now && lp_view_now-kl.lp_ref_ms <= 120) S=0;
      }
      if (gs && S && S->n && S->lp_gen == lp_gen && rs == 1 && v->known && M->lp_gen == lp_gen && lp_dist_valid &&
          lp_ref_valid && lp_ref_idx == st.lane_idx && lp_ref_cur == cur &&
          st.has_lane_show && st.lane_show) v->lp_generation = lp_gen;
#endif
#ifdef RGHOOK_KOMBI
      if(gs && hw.phase==2 && hw.gen==lp_gen && rs==1 && cur==st.cur_idx && hw.cur==cur &&
          !strcmp(st.src,"TMAP") && hw_exit(M) && !kl.need_ref && !kl.blocked &&
          (!S || st.lane_idx==hw.ref)) {
        S=&hw.row; v->lane_index=hw.ref;
        /* Reuse LP-08 first-row debounce, only for a confirmed current-generation row. */
        if (v->known && M->lp_gen==hw.gen) v->lp_generation=hw.gen;
      }
#endif
      if (S)
        for (u32 q = 0; q < S->n && q < 8; q++) {
          struct rg_lane *L = &v->lanes[v->nl++];
          L->status = S->l[q].status;
          L->hl = S->l[q].hl;
          L->na = S->l[q].na;
          for (u32 a = 0; a < L->na && a < 4; a++)
            L->ang[a] = S->l[q].ang[a];
        }
    }
  }
#ifdef RGHOOK_KOMBI
  if (gs && bt.pending && rs == 1 && v->index == bt.idx && st.cur_idx == bt.idx) {
    u32 now = rg_now_ms();
    if (now) {
      v->transition_pending = 1;
      v->transition_age = now - bt.started;
      v->transition_ready = bt.dist_evidence && v->known &&
          (v->nl || (bt.off_evidence && st.has_lane_show && !st.lane_show));
    }
  }
  if (gs && have && kl.ic_alias_valid && v->index == st.cur_idx) v->index = kl.ic_alias_index;
#endif
  st_unlock();
  return have;
}
int rg_file_read(const char *path, char *buf, unsigned cap) {
  init();
  int fd = r_open(path, 0);
  if (fd < 0)
    return -1;
  long n = r_read(fd, buf, cap ? cap - 1 : 0);
  r_close(fd);
  if (n < 0)
    n = 0;
  if (cap)
    buf[n] = 0;
  return (int)n;
}
int rg_file_write(const char *path, const char *text) {
  init();
  int fd = r_open(path, 0x301, 0644);
  if (fd < 0)
    return -1;
  r_write(fd, text, strlen(text));
  r_close(fd);
  return 0;
}
void rg_file_unlink(const char *path) {
  init();
  r_unlink(path);
}
long rg_fd_read(int fd, void *buf, unsigned n) {
  init();
  return r_read(fd, buf, n);
}
#if defined(RGHOOK_KOMBI) || defined(RGHOOK_MOST)
/* The watcher (ksh, P_NOWAITO so it outlives mm-ipod; mm-ipod lives for one CarPlay session): polls our pid every 3 s, then has
   libcpprobe.so clear what a marker still names us for. RGHOOK_NO_WATCH: none (tests). */
extern int spawnle(int, const char *, const char *, ...);
extern int getpid(void);
void rg_watch_once(void) {
  static volatile int done;
  if (__atomic_exchange_n(&done, 1, __ATOMIC_ACQ_REL))
    return;
  if (getenv("RGHOOK_NO_WATCH"))
    return;
  /* CPA Refine 1.3.2_Test (NEXTHUD AGENTS.md, the 8-byte rule: an unaligned buffer handed to spawn() reset a G30 with SIGBUS in
     libc): everything handed to spawnle() 8-byte aligned */
  static const char lib[] __attribute__((aligned(8))) = "/var/opt/hmi/data/rw/Plugins/CarPlayMenu/libcpprobe.so";
  static const char kKsh[] __attribute__((aligned(8))) = "/bin/ksh";
  static const char kKsh0[] __attribute__((aligned(8))) = "ksh";
  static const char kDashC[] __attribute__((aligned(8))) = "-c";
  static char e0[] __attribute__((aligned(8))) = "PATH=/bin:/usr/bin:/proc/boot";
  const char *mk = getenv("RGHOOK_MARKER");
  static char sc[512] __attribute__((aligned(8)));
  int pid = getpid();
  snprintf(sc, sizeof sc,
           "while kill -0 %d 2>/dev/null; do sleep 3; done; [ -f %s ] && CPM_CLEAR=%d CPM_KOMBI_MARKER=%s LD_PRELOAD=%s /bin/cat"
           " < /dev/null > /dev/null 2>&1",
           pid, lib, pid, mk && *mk ? mk : RG_KOMBI_MARKER, lib);
  /* CPA_own v1.5.01 (car test 2026-12-01): after Restart CarPlay the watcher's libcpprobe.so could not dlopen
     libsys_dsi_colibry.gpp.so.8 ("not found", the arrow stayed): its environment had PATH only. mm-ipod's LD_LIBRARY_PATH goes
     along now. */
  static char ldp[640] __attribute__((aligned(8)));
  static char *envp[3] __attribute__((aligned(8)));
  const char *lp = getenv("LD_LIBRARY_PATH");
  envp[0] = e0;
  envp[1] = 0;
  envp[2] = 0;
  if (lp && *lp) {
    snprintf(ldp, sizeof ldp, "LD_LIBRARY_PATH=%s", lp);
    envp[1] = ldp;
  }
  char b[760];
  if (spawnle(3 /* P_NOWAITO */, kKsh, kKsh0, kDashC, sc, (char *)0, envp) == -1) {
    log_text("watcher not started: an arrow left when mm-ipod ends stays until the next session\n");
    return;
  }
  snprintf(b, sizeof b, "watcher started for pid %d (clears an arrow left when mm-ipod ends; LD_LIBRARY_PATH %s)\n", pid,
           lp && *lp ? lp : "(none)");
  log_text(b);
}
#endif
/* The calling thread's priority down to at most max (QNX getprio / setprio of pid 0 = the calling thread, looked up at run time so
   nothing new is linked). Returns the priority it had, -1 = unknown (not QNX). */
int rg_lower_priority(int max) {
  void *h = dlopen("libc.so.3", 2);
  int (*gp)(int) = h ? (int (*)(int))dlsym(h, "getprio") : 0;
  int (*sp)(int, int) = h ? (int (*)(int, int))dlsym(h, "setprio") : 0;
  if (!gp || !sp)
    return -1;
  int p = gp(0);
  if (p > max)
    sp(0, max);
  return p;
}
void rg_log_line(const char *s) {
  char b[1400]; /* v1.1: the HUD's detailed lines carry all their bytes */
  snprintf(b, sizeof b, "%s\n", s);
  log_text(b);
}
long read(int fd, void *buf, size_t n) {
  init();
  if (fd != transport_fd || transport_fd < 0 || n == 0)
    return r_read(fd, buf, n);
  u8 *b = (u8 *)buf;
  if (ready_len) { /* decided bytes a tiny buffer could not take: before anything else */
    u32 m = ready_len < n ? ready_len : (u32)n;
    memcpy(b, ready_buf, m);
    memmove(ready_buf, ready_buf + m, ready_len - m);
    ready_len -= m;
    return (long)m;
  }
  for (;;) {
    u32 h = held_len;
    if (h >= n) {
      /* The held packet start does not fit the driver's buffer with anything after it (its reads are smaller than a route
         guidance packet, as on a wireless link): it is completed in held_buf, reading only the bytes it lacks, so nothing after it
         is taken from the descriptor and it still goes first. Until 1.3.1 the new bytes went out ahead of it. */
      u32 need = unit_need(held_buf, h);
      if (need > h && need <= sizeof held_buf) { /* (a longer one goes on as it is: scan_in holds none) */
        long k = r_read(fd, held_buf + h, need - h);
        if (k <= 0)
          return k; /* no new data (timeout/EAGAIN): the held bytes stay */
        held_len = h + (u32)k;
        continue;
      }
      memcpy(stage_buf, held_buf, h); /* decided: through scan_in from a copy (it may hold a new start in held_buf) */
      held_len = 0;
      u32 out = scan_in(stage_buf, h), m = out < n ? out : (u32)n;
      if (out - m > sizeof ready_buf) /* cannot happen: at most 16 bytes come out of a unit read up to its need */
        out = m + (u32)sizeof ready_buf;
      memcpy(b, stage_buf, m);
      memcpy(ready_buf, stage_buf + m, out - m);
      ready_len = out - m;
      if (m)
        return (long)m;
      continue;
    }
    if (h) {
      memcpy(b, held_buf, h);
      held_len = 0;
    }
    long k = r_read(fd, b + h, n - h);
    if (k <= 0) {
      held_len = h; /* still in held_buf */
      return k;
    } /* no new data (timeout/EAGAIN): say so, keep the held_buf bytes */
    u32 out = scan_in(b, h + (u32)k);
    if (out)
      return (long)out; /* nothing but a packet start so far: its rest is on the way, wait for it */
  }
}
