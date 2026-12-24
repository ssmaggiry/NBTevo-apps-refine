// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// libcpprobe.so — the cluster from a shell on hu-omap, as LD_PRELOAD of /bin/cat (the constructor does the work and exits; the host
// command never runs). A freestanding LD_PRELOAD like reboot.c (no crt for a standalone binary in this toolchain).
//
//   LD_PRELOAD=libcpprobe.so /bin/cat                 the installer's detection: prints one line
//       "kombi=1"           the KOMBI's route-guidance port answers (160.48.199.96:30502): G-series / J29, CarPlay directions go there
//       "kombi=0 <reason>"  no Ethernet KOMBI: the MOST HUDTerminal path (F-series)
//     only a TCP connect, closed at once: nothing is sent to the KOMBI.
//   CPM_CLEAR=<pid> [CPM_KOMBI_MARKER=<file>] LD_PRELOAD=libcpprobe.so /bin/cat
//       librghook's watcher (rg_watch_once, rghook.c), after the mm-ipod <pid> has ended. For each marker that still names that pid an
//       arrow it showed may still be up, and goes: the KOMBI's (RG_KOMBI_MARKER): the factory cancel (kombi.h Client::cancel); the
//       MOST HUDTerminal's (RG_MOST_MARKER, librghook-most / -both): the factory's end-of-route state (hud.h drawClear, through our own
//       MOST client). Then the marker goes. Logged to /var/iap/rghook.log. A newer session's marker is left alone.
//   CPM_SYNC=1 LD_PRELOAD=libcpprobe.so /bin/cat
//       1.5.3 (ghackt/Carplay-advanced-installer issue #45: "Note: sync is not installed; no explicit filesystem flush will be
//       requested", and the phone app reset the ECU right after the install): libc's sync(), as libcpreboot.so does before its
//       reboot, then "synced". The installer's flush on a unit without the sync command. Nothing else runs (no probe, no network).
//   CPM_SHA256=<file> LD_PRELOAD=libcpprobe.so /bin/cat
//       CPA Refine 1.0.0: the file's SHA-256 in hex, for usb.sh's check of a USB update ("-": the file cannot be read)
//   CPM_VOICE=make|check CPM_VOICE_SRC=<Connectivity> CPM_VOICE_DST=<copy> LD_PRELOAD=libcpprobe.so /bin/cat
//       CPA Refine 1.1.6 / 1.2.0: the CarPlay voice patch (voiceMake, voiceCheck below): "voice=ok ..." / "voice=fail <why>" / "voice=no <why>"
//   CPM_WIDGET=1 LD_PRELOAD=libcpprobe.so /bin/cat
//       CPA Refine 1.3.2_Test: the safe-drive HUD widget (src/widget.h), started once a boot by boot.sh; never returns
//   CPM_KOMBI_ADDR=a.b.c.d:port   another KOMBI address (tests)
#ifdef KOMBI_HOST
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#else
extern "C" {
char *getenv(const char *);
int open(const char *, int, ...);
long read(int, void *, unsigned long);
long write(int, const void *, unsigned long);
int unlink(const char *);
void _exit(int);
int snprintf(char *, unsigned long, const char *, ...);
void sync(void);
long lseek(int, long, int);
int chmod(const char *, unsigned);
int rename(const char *, const char *);
}
#endif
#include "kombi.h"
#include "rgview.h"
#ifndef KOMBI_HOST
#include "widget.h"  // CPA Refine 1.3.2_Test: CPM_WIDGET=1, the safe-drive HUD widget's loop (started by boot.sh)
#endif
#ifndef KOMBI_HOST
extern "C" int usleep(unsigned);
#endif

// clang's EABI helpers for aligned block copies; QNX's libc.so.3 does not export them
extern "C" {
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

namespace {

void out(int fd, const char *s) {
  unsigned long n = 0;
  while (s[n])
    n++;
  write(fd, s, n);
}

void target(kombi::Client &c) {
  c.init();
  const char *a = getenv("CPM_KOMBI_ADDR");
  unsigned char ip[4];
  unsigned short port;
  if (a && kombi::parseAddr(a, ip, port))
    c.init(ip, port, 3000);
}

void logLine(const char *m) {
  int lf = open("/var/iap/rghook.log", 0x109 /* O_WRONLY | O_CREAT | O_APPEND */, 0644);
  if (lf < 0)
    return;
  out(lf, m);
  out(lf, "\n");
  close(lf);
}

// the marker exists and names pid (its first line)
bool names(const char *marker, const char *pid) {
  char b[16] = { 0 };
  int fd = open(marker, 0);
  if (fd < 0)
    return false;  // cleared by the session itself, or by the next one
  long n = read(fd, b, sizeof b - 1);
  close(fd);
  if (n <= 0)
    return false;
  for (int i = 0; b[i]; i++)
    if (b[i] == '\n')
      b[i] = 0;
  unsigned k = 0;
  while (pid[k] && b[k] == pid[k])
    k++;
  return !pid[k] && !b[k];
}

void clearKombi(const char *pid) {
  const char *marker = getenv("CPM_KOMBI_MARKER");
  if (!marker || !*marker)
    marker = RG_KOMBI_MARKER;
  if (!names(marker, pid))
    return;
  static kombi::Client c;
  static kombi::Graph g;
  target(c);
  g.init();
  bool ok = c.cancel(g);
  if (ok)
    unlink(marker);
  char m[160];
  snprintf(m, sizeof m, "kombi: mm-ipod %s ended with an arrow shown: %s", pid, ok ? "cleared" : "clear FAILED");
  logLine(m);
}

void clearMost(const char *pid) {  // CPA Refine 1.1.4: G series only, no MOST HUDTerminal (librghook-most / -both are not built)
  (void)pid;
}

// CPA Refine 1.0.0: CPM_SHA256=<file> LD_PRELOAD=libcpprobe.so /bin/cat prints the file's SHA-256 in hex ("-" if it cannot be read):
// usb.sh checks a USB update against its SHA256SUMS before installing (hu-omap has no sha256 command).
typedef unsigned int u32;
typedef unsigned char u8;
struct Sha {
  u32 h[8], n;
  unsigned long long len;
  u8 b[64];
  static u32 rr(u32 x, int k) { return (x >> k) | (x << (32 - k)); }
  void init() {
    static const u32 iv[8] = { 0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19 };
    for (int i = 0; i < 8; i++)
      h[i] = iv[i];
    n = 0;
    len = 0;
  }
  void block() {
    static const u32 k[64] = {
      0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01,
      0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc,
      0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147,
      0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
      0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08,
      0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208,
      0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2 };
    u32 w[64];
    for (int i = 0; i < 16; i++)
      w[i] = (u32)b[4 * i] << 24 | (u32)b[4 * i + 1] << 16 | (u32)b[4 * i + 2] << 8 | b[4 * i + 3];
    for (int i = 16; i < 64; i++) {
      u32 s0 = rr(w[i - 15], 7) ^ rr(w[i - 15], 18) ^ (w[i - 15] >> 3), s1 = rr(w[i - 2], 17) ^ rr(w[i - 2], 19) ^ (w[i - 2] >> 10);
      w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    u32 a = h[0], bb = h[1], c = h[2], d = h[3], e = h[4], f = h[5], g = h[6], hh = h[7];
    for (int i = 0; i < 64; i++) {
      u32 t1 = hh + (rr(e, 6) ^ rr(e, 11) ^ rr(e, 25)) + ((e & f) ^ (~e & g)) + k[i] + w[i];
      u32 t2 = (rr(a, 2) ^ rr(a, 13) ^ rr(a, 22)) + ((a & bb) ^ (a & c) ^ (bb & c));
      hh = g, g = f, f = e, e = d + t1, d = c, c = bb, bb = a, a = t1 + t2;
    }
    h[0] += a, h[1] += bb, h[2] += c, h[3] += d, h[4] += e, h[5] += f, h[6] += g, h[7] += hh;
  }
  void add(const u8 *p, u32 m) {
    for (u32 i = 0; i < m; i++) {
      b[n++] = p[i];
      if (n == 64) {
        block();
        n = 0;
      }
    }
    len += m;
  }
  void hex(char *o) {
    unsigned long long bits = len * 8;
    u8 one = 0x80, z = 0;
    add(&one, 1);
    while (n != 56)
      add(&z, 1);
    for (int i = 7; i >= 0; i--) {
      u8 c = (u8)(bits >> (8 * i));
      add(&c, 1);
    }
    static const char d[] = "0123456789abcdef";
    for (int i = 0; i < 32; i++) {
      u8 c = (u8)(h[i / 4] >> (24 - 8 * (i % 4)));
      o[2 * i] = d[c >> 4];
      o[2 * i + 1] = d[c & 15];
    }
    o[64] = '\n';
    o[65] = 0;
  }
};
void sha256File(const char *path) {
  static Sha s;
  static u8 buf[4096];
  int fd = open(path, 0);
  if (fd < 0) {
    out(1, "-\n");
    return;
  }
  s.init();
  for (;;) {
    long r = read(fd, buf, sizeof buf);
    if (r < 0) {
      out(1, "-\n");
      return;
    }
    if (r == 0)
      break;
    s.add(buf, (u32)r);
  }
  close(fd);
  char o[66];
  s.hex(o);
  out(1, o);
}

// CPA Refine 1.1.6, 1.2.0: the CarPlay voice patch (PirouetteFlip's carplay-no-destination-voice, the MINI installer's "EVO ID6"
// signature). CPM_VOICE=make writes a patched copy of Connectivity (never the system file); boot.sh links it over the original at
// every boot after CPM_VOICE=check. One word:
//   CDipoConDipoConnectionMasterClient::handleAltAudioUpdate (0x4FC44C): the CarPlay voice (source 23 -> sink 4) is connected only
//   while CarPlay guides a route (`beq` on the TurnByTurn flag) -> `nop`: the guidance voice with no destination too (speed cameras,
//   bumps in Kakao's safe-driving mode).
// 1.2.0 (the owner, 2026-12-17): 1.1.6's second change (the duck level handed on as 1.0) is gone: it did not keep the music up (the
// BMW audio switches the whole CarPlay sound to the navigation channel and volume), so the music is lowered as in the factory.
// The word offset is a file offset of one known build only (its SHA-256 below); any other file is left alone. The 1.1.6 copy
// (three words) is not this patch: voiceCheck says "voice=no" for it and the 1.2.0 install makes the new copy.
struct VoiceWord {
  u32 off;
  u8 from[4], to[4];
};
enum { kVoiceWords = 1 };
struct VoiceBuild {
  unsigned long size;
  const char *sha, *patchedSha, *sha116;  // the original, this patch, 1.1.6's copy (TurnByTurn + duck 1.0)
  VoiceWord w[kVoiceWords];
  u32 ctxOff;  // 20 bytes around the TurnByTurn beq, as the MINI patch's "EVO ID6 (F33 LCI)" signature
  u8 ctx[20];
};
const VoiceBuild kVoice[] = {
  { 7529956, "ac9cbe1b248c9e947bdaabf8d4250d3fdfa48256dad3c0e847b6bbb6c73b50f2",
    "3cf08f15914662639120ede38babad9f1d7bdb70993f07ff40fec295a033bd43",
    "e057b7cfa39eed56570937d75ac8e906f5f294984766bb316a276323ab447053",  // G30 NBTEvo_ID5_2403 (2026-12-17)
    { { 0x4FC44C, { 0x19, 0x00, 0x00, 0x0a }, { 0x00, 0x00, 0xa0, 0xe1 } } },
    0x4FC440,
    { 0x2c, 0x30, 0x93, 0xe5, 0x33, 0xff, 0x2f, 0xe1, 0x00, 0x00, 0x50, 0xe3, 0x19, 0x00, 0x00, 0x0a, 0x24, 0x30, 0x94, 0xe5 } },
};
#ifdef KOMBI_HOST
enum { kORdWr = O_RDWR, kOCreat = O_CREAT, kOTrunc = O_TRUNC };
#else
enum { kORdWr = 2, kOCreat = 0x100, kOTrunc = 0x200 };  // QNX
#endif

bool vHash(const char *path, char *o, unsigned long *size) {  // o: 66 bytes
  static Sha s;
  static u8 buf[8192];
  int fd = open(path, 0);
  if (fd < 0)
    return false;
  s.init();
  unsigned long n = 0;
  for (;;) {
    long r = read(fd, buf, sizeof buf);
    if (r < 0) {
      close(fd);
      return false;
    }
    if (r == 0)
      break;
    s.add(buf, (u32)r);
    n += (unsigned long)r;
  }
  close(fd);
  s.hex(o);
  o[64] = 0;
  *size = n;
  return true;
}
bool vEq(const char *a, const char *b) {
  while (*a && *a == *b)
    a++, b++;
  return *a == *b;
}
bool vMem(const u8 *a, const u8 *b, int n) {
  for (int i = 0; i < n; i++)
    if (a[i] != b[i])
      return false;
  return true;
}
bool vReadAt(int fd, u32 off, u8 *b, int n) {
  return lseek(fd, (long)off, 0) == (long)off && read(fd, b, (unsigned long)n) == n;
}
unsigned long vSize(int fd) {
  long e = lseek(fd, 0, 2);
  return e < 0 ? 0 : (unsigned long)e;
}
void vSay(const char *a, const char *b) {
  out(1, a);
  if (b) {
    out(1, " ");
    out(1, b);
  }
  out(1, "\n");
}
// the words of one file: 0 = all `from` (the original), 1 = all `to` (patched), -1 = neither or unreadable
int vState(int fd, const VoiceBuild &v) {
  int st = -2;
  for (int i = 0; i < kVoiceWords; i++) {
    u8 b[4];
    if (!vReadAt(fd, v.w[i].off, b, 4))
      return -1;
    int t = vMem(b, v.w[i].from, 4) ? 0 : vMem(b, v.w[i].to, 4) ? 1 : -1;
    if (t < 0 || (st != -2 && t != st))
      return -1;
    st = t;
  }
  return st;
}
// 1.2.0: 1.1.6's copy also changed the duck level (0x504604, 0x504608); the check below tells it from this patch without hashing
bool vDuck116(int fd) {
  static const u8 a[4] = { 0x00, 0x7b, 0xb7, 0xee };
  u8 b[4];
  return vReadAt(fd, 0x504604, b, 4) && vMem(b, a, 4);
}

void voiceMake(const char *src, const char *dst) {
  char h[66];
  unsigned long size = 0;
  if (!vHash(src, h, &size))
    return vSay("voice=fail", "the original cannot be read");
  const VoiceBuild *v = 0;
  for (unsigned i = 0; i < sizeof kVoice / sizeof kVoice[0]; i++)
    if (size == kVoice[i].size && vEq(h, kVoice[i].sha))
      v = &kVoice[i];
  if (!v) {
    for (unsigned i = 0; i < sizeof kVoice / sizeof kVoice[0]; i++)
      if (size == kVoice[i].size && (vEq(h, kVoice[i].patchedSha) || vEq(h, kVoice[i].sha116)))
        return vSay("voice=fail", "the system file is already patched (another patch tool?): left alone");
    char m[120];
    snprintf(m, sizeof m, "unknown Connectivity (%lu bytes, sha256 %.16s...): left alone", size, h);
    return vSay("voice=fail", m);
  }
  char tmp[300];
  snprintf(tmp, sizeof tmp, "%s.tmp", dst);
  unlink(tmp);
  int in = open(src, 0), o = open(tmp, kORdWr | kOCreat | kOTrunc, 0775);
  if (in < 0 || o < 0) {
    if (in >= 0)
      close(in);
    if (o >= 0)
      close(o);
    unlink(tmp);
    return vSay("voice=fail", "the copy cannot be written");
  }
  static u8 buf[8192];
  unsigned long n = 0;
  bool ok = true;
  for (;;) {
    long r = read(in, buf, sizeof buf);
    if (r < 0) {
      ok = false;
      break;
    }
    if (r == 0)
      break;
    if (write(o, buf, (unsigned long)r) != r) {
      ok = false;
      break;
    }
    n += (unsigned long)r;
  }
  close(in);
  u8 c[20];
  const char *why = 0;
  if (!ok || n != v->size)
    why = "copying failed (disk full?)";
  else if (!vReadAt(o, v->ctxOff, c, 20) || !vMem(c, v->ctx, 20))
    why = "the TurnByTurn check is not where it was expected";
  else if (vState(o, *v) != 0)
    why = "the words to patch are not the expected ones";
  for (int i = 0; !why && i < kVoiceWords; i++)
    if (lseek(o, (long)v->w[i].off, 0) != (long)v->w[i].off || write(o, v->w[i].to, 4) != 4)
      why = "writing the patch failed";
  if (!why && vState(o, *v) != 1)
    why = "the patched words read back wrong";
  close(o);
  if (!why) {
    unsigned long s2 = 0;
    if (!vHash(tmp, h, &s2) || s2 != v->size || !vEq(h, v->patchedSha))
      why = "the patched copy's sha256 is not the expected one";
  }
  if (!why) {
    chmod(tmp, 0775);
    unlink(dst);
    if (rename(tmp, dst) != 0)
      why = "the copy cannot be renamed";
  }
  if (why) {
    unlink(tmp);
    return vSay("voice=fail", why);
  }
  vSay("voice=ok", "made: no-destination voice (TurnByTurn check off)");
}

void voiceCheck(const char *src, const char *dst) {
  int a = open(src, 0), b = open(dst, 0);
  const char *why = 0;
  if (a < 0)
    why = "no original";
  else if (b < 0)
    why = "no patched copy";
  else {
    unsigned long sa = vSize(a), sb = vSize(b);
    const VoiceBuild *v = 0;
    for (unsigned i = 0; i < sizeof kVoice / sizeof kVoice[0]; i++)
      if (sa == kVoice[i].size && sb == kVoice[i].size)
        v = &kVoice[i];
    u8 c[20];
    if (!v)
      why = "sizes differ from the known build (firmware changed?)";
    else if (!vReadAt(a, v->ctxOff, c, 20) || !vMem(c, v->ctx, 20) || vState(a, *v) != 0 || vDuck116(a))
      why = "the original is not the known build (firmware changed?)";
    else if (vState(b, *v) != 1)
      why = "the copy is not patched";
    else if (vDuck116(b))
      why = "the copy is 1.1.6's (duck level 1.0): install again";
  }
  if (a >= 0)
    close(a);
  if (b >= 0)
    close(b);
  vSay(why ? "voice=no" : "voice=ok", why);
}

__attribute__((constructor)) void cpProbe() {
#ifndef KOMBI_HOST
  const char *wg = getenv("CPM_WIDGET");
  if (wg && (wg[0] == '1' || wg[0] == '2') && !wg[1]) {  // CPA Refine 1.3.2_Test: the widget's loop (src/widget.h); never returns but by _exit
    cpwl::run(wg[0] == '2');  // 2: safe mode, the menu's USB rows only (1.4.3_Test)
    _exit(0);
  }
#endif
  const char *vm = getenv("CPM_VOICE");
  if (vm && *vm) {  // CPA Refine 1.1.6, 1.2.0: the CarPlay voice patch
    const char *src = getenv("CPM_VOICE_SRC"), *dst = getenv("CPM_VOICE_DST");
    if (!src || !*src || !dst || !*dst)
      vSay("voice=fail", "CPM_VOICE_SRC and CPM_VOICE_DST are needed");
    else if (vEq(vm, "make"))
      voiceMake(src, dst);
    else
      voiceCheck(src, dst);
    _exit(0);
  }
  const char *sh = getenv("CPM_SHA256");
  if (sh && *sh) {  // CPA Refine 1.0.0: usb.sh's check of a USB update
    sha256File(sh);
    _exit(0);
  }
  const char *sy = getenv("CPM_SYNC");
  if (sy && sy[0] == '1' && !sy[1]) {  // 1.5.3: the installer's flush (no sync command on hu-omap)
    sync();
    out(1, "synced\n");
    _exit(0);
  }
  const char *pid = getenv("CPM_CLEAR");
  if (pid && *pid) {
    clearKombi(pid);
    clearMost(pid);
    _exit(0);
  }
  static kombi::Client c;
  target(c);
  out(1, c.probe(1500) ? "kombi=1\n" : "kombi=0 ");
  if (c.detail[0]) {
    out(1, c.detail);
    out(1, "\n");
  }
  _exit(0);
}

}  // namespace
