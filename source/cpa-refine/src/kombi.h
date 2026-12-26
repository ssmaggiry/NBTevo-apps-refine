// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Required Notice: Copyright (c) 2026 nanaisu - NBT-AAD (https://github.com/Sq00ky/Supra-iDrive6-Android-Auto)
//
// CarPlay directions on an Ethernet KOMBI (G-series, J29): the KOMBI's own route-guidance service BMW.IC.Guidance, SOME/IP 0xB006 over
// TCP 160.48.199.96:30502, draws the arrow, distance, street and lane row in the cluster and the windscreen HUD. The MOST HUDTerminal
// path (hud.h, in the HMI) is for F-series clusters. The KOMBI is driven from librghook-kombi.so in mm-ipod (rgkombi.cpp), which the
// installer puts in place of librghook.so when its probe (libcpprobe.so, probe.cpp) finds the KOMBI; it works without the menu plugin.
//
// A port of NBT-AAD's car-verified KOMBI stack (milestone-7/src/cluster: j29_graph.hpp, j29_client.cpp, j29_display.cpp; the same
// stack ftojke/BMW-iDrive6-CarPlay-HUD reuses on a G30) to this freestanding plugin: no STL, no floating point, no division, fixed
// buffers, socket calls looked up at run time. The graph is NBT-AAD's captured factory route start (kombitemplate.h, their
// j29_graph_template.hpp unchanged), replayed byte for byte with only the car-proven fields patched:
//   ManeuverDescription 0x0F  direction enum at body[33]
//   ManeuverDistance    0x1D  distance text (UTF-16BE at the FEFF BOM), the unit byte after it, the red bar at body[22] (255 = hidden)
//   TextResource        0x03  road name
//   lanes                     one lane model 0x1B (method 0x0010) before maneuver 0's 0x0F nodes, which then list it; the template's
//                             own lane models dropped; a 0x11 destination info with the car's route position keeps the row on
// Safety as in NBT-AAD: only whitelisted methods (never 0x0001 create / dispose: the factory owns the instance), our own client id,
// one reconnect per frame, a reply that is not a matching E_OK stops the output (rejected), the clear is the factory's 6-frame cancel
// on a fresh connection with the state-0 frame alone as a fallback.
// Not here (NBT-AAD watches sloginfo for it): stepping aside while the BMW navigation guides. Do not start a BMW route while CarPlay
// guides on such a car.
//
// Host tests: tests/test_kombi.py builds this with KOMBI_HOST (the Mac's own socket calls) against a fake KOMBI.
#pragma once

#include <stdint.h>
#include <stddef.h>
#include "kombitemplate.h"
#include "rgview.h"

#ifdef KOMBI_HOST
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#else
extern "C" {
void *dlopen(const char *, int);
void *dlsym(void *, const char *);
int usleep(unsigned);
int close(int);
int fcntl(int, int, ...);
void *memcpy(void *, const void *, __SIZE_TYPE__);
void *memset(void *, int, __SIZE_TYPE__);
}
#endif

namespace kombi {

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned u32;
namespace T = nbt::kombinav::tmpl;

void (*g_log)(const char *) = 0;
void (*g_d1_frame)(const char *, u16, u16, const u8 *, u32) = 0;
void (*g_d1_context)(const char *, u32, u32, u32, u32, u32, u32) = 0;
int (*g_debug)(void) = 0;  // switch debug_log (rg_debug_log): the per-maneuver lines only with it; none = off
// v1.9.01: the menu's car type "BMW G series (Ethernet cluster)" (switch kombi_g, rgkombi.cpp): the changes a BMW G30 owner made on
// CPA_own v1.7 with TMAP (composite lane arrows, a 120 ms position feed with Type 17 / 33 kept on one position, the lane row held,
// a maneuver told by its index and route). Off (every other car): exactly as v1.9. compositeOff: the KOMBI refused a lane row with
// more than one arrow in a lane once; from then on one arrow a lane, for the session (our fallback; the author's had none).
inline bool &gSeries() {
  static bool v = false;
  return v;
}
inline bool &compositeOff() {
  static bool v = false;
  return v;
}
// diagnostics (the G30 owner's "D1"), set by rgkombi.cpp only for the G series with debug_log

// ---- KOMBI vocabulary (BMW.IC.Guidance; values from NBT-AAD: LEFT 6 / RIGHT 7 / DESTINATION 10 car-verified, the rest by name) -------
enum {
  kStraight = 1,
  kHalfLeft = 2,
  kHalfRight = 3,
  kTightLeft = 4,
  kTightRight = 5,
  kLeft = 6,
  kRight = 7,
  kUturnLeft = 8,
  kUturnRight = 9,
  kDestination = 10,
  kRoundaboutCw = 14,
  kRoundaboutCcw = 15,
  kHwyInLeft = 25,
  kHwyInRight = 26,
  kHwyOutLeft = 28,
  kHwyOutRight = 29,
  kLaneChangeLeft = 32,
  kLaneChangeRight = 33
};
enum {
  kUnitKm = 0,
  kUnitMi = 1,
  kUnitM = 3,
  kUnitYd = 4,
  kUnitFt = 5
};
enum {
  kLaneTake = 1,
  kLaneOther = 2,
  kLaneMax = 8
};

// a turn by its exit angle alone (positive = right), with the MOST HUD's limits (hudshapes.h byAngle): straight, half, turn, tight,
// U-turn to the driving side's side
inline int byAngle(int a, bool lht) {
  int m = a < 0 ? -a : a;
  bool left = a < 0;
  if (m <= 20)
    return kStraight;
  if (m <= 65)
    return left ? kHalfLeft : kHalfRight;
  if (m <= 125)
    return left ? kLeft : kRight;
  if (m <= 165)
    return left ? kTightLeft : kTightRight;
  return lht ? kUturnRight : kUturnLeft;
}
// iAP2 maneuver type (RouteGuidanceManeuverUpdate 0x5202, as hudshapes.h draws them) -> KOMBI direction. side: 1 = left-hand traffic.
// angle: the exit angle, positive = right; ramps without a side in the type go by it, else by the traffic side.
// 1.6.3 (J29 / A90 Supra, Google Maps and Apple Maps: "wrong directional arrows"): no turn (0), straight ahead (3), follow road (5)
// and types newer than this list go by the exit angle, as the MOST HUD has always drawn them (hudshapes.h shapeOf); until 1.6.2 the
// KOMBI showed straight on for them whatever the angle (or the clock direction of the description, rghook.c exit_fallback) said.
inline int direction(u32 type, int angle, u32 side) {
  bool lht = side == 1;
  int uturn = lht ? kUturnRight : kUturnLeft, round = lht ? kRoundaboutCw : kRoundaboutCcw;
  bool rampLeft = angle != 0 ? angle < 0 : lht;
  int a = angle < -180 ? -180 : angle > 180 ? 180 : angle;
  switch (type) {
    case 0:
    case 3:
    case 5:
      return byAngle(a, lht);
    case 1:
    case 20:
      return kLeft;
    case 2:
    case 21:
      return kRight;
    case 4:
    case 18:
    case 26:
      return uturn;
    case 6:
    case 7:
    case 19:
      return round;
    case 8:
      return rampLeft ? kHwyOutLeft : kHwyOutRight;
    case 9:
      return rampLeft ? kHwyInLeft : kHwyInRight;
    case 10:
    case 12:
    case 24:
    case 25:
    case 27:
      return kDestination;
    case 13:
    case 49:
      return kHalfLeft;
    case 14:
    case 50:
      return kHalfRight;
    case 22:
      return kHwyOutLeft;
    case 23:
      return kHwyOutRight;
    case 47:
      return kTightLeft;
    case 48:
      return kTightRight;
    case 52:
      return kLaneChangeLeft;
    case 53:
      return kLaneChangeRight;
    default:  // 28..46 roundabout exits; types after 53 by the angle; ferry, start, change highway (51): straight on
      return type >= 28 && type <= 46 ? round : type > 53 ? byAngle(a, lht) : kStraight;
  }
}
// a lane's direction (degrees, positive = right) -> KOMBI lane arrow
inline int laneArrow(int a) {
  bool left = a < 0;
  int m = left ? -a : a;
  if (m <= 20)
    return kStraight;
  if (m <= 60)
    return left ? kHalfLeft : kHalfRight;
  if (m <= 120)
    return left ? kLeft : kRight;
  if (m <= 170)
    return left ? kTightLeft : kTightRight;
  return left ? kUturnLeft : kUturnRight;
}
// iAP2 distance units 0 km, 1 mi, 2 m, 3 yd, 4 ft -> the KOMBI unit byte; or by the iPhone's unit text
inline int unitOf(u32 iap2) {
  static const u8 k[5] = { kUnitKm, kUnitMi, kUnitM, kUnitYd, kUnitFt };
  return iap2 < 5 ? k[iap2] : -1;
}
inline int unitOfText(const char *u) {
  if (!u || !u[0])
    return -1;
  if (u[0] == 'k' && u[1] == 'm' && !u[2])
    return kUnitKm;
  if (u[0] == 'm' && u[1] == 'i' && !u[2])
    return kUnitMi;
  if (u[0] == 'm' && !u[1])
    return kUnitM;
  if (u[0] == 'y' && u[1] == 'd' && !u[2])
    return kUnitYd;
  if (u[0] == 'f' && u[1] == 't' && !u[2])
    return kUnitFt;
  return -1;
}

// ---- bytes ------------------------------------------------------------------------------------------------------------------------
inline void putU32(u8 *b, u32 v) {
  b[0] = (u8)(v >> 24);
  b[1] = (u8)(v >> 16);
  b[2] = (u8)(v >> 8);
  b[3] = (u8)v;
}
inline u32 getU32(const u8 *b) {
  return (u32)b[0] << 24 | (u32)b[1] << 16 | (u32)b[2] << 8 | b[3];
}
// IEEE doubles of whole metres 0..2^31 without floating point (the head unit's libc has no soft-float helpers): big-endian bytes
inline u32 f64ToU(const u8 *p) {
  u32 hi = getU32(p), lo = getU32(p + 4);
  if (hi >> 31)
    return 0;
  int e = (int)((hi >> 20) & 0x7ff) - 1023;
  if (e < 0)
    return 0;
  if (e > 30)
    return 0x7fffffff;
  u32 m = (hi & 0xfffff) | 0x100000;  // the top 21 bits of the 53-bit mantissa
  int s = 52 - e;                     // 22..52
  return s >= 32 ? m >> (s - 32) : (m << (32 - s)) | (lo >> s);
}
inline void uToF64(u8 *p, u32 v) {
  u32 hi = 0, lo = 0;
  if (v) {
    int k = 31;
    while (!(v >> k))
      k--;
    u32 f = v ^ (1u << k);
    int s = 52 - k;  // fraction bits, shifted to bit 52 - k
    hi = (u32)(k + 1023) << 20;
    if (s >= 32)
      hi |= f << (s - 32);
    else {
      hi |= f >> (32 - s);
      lo = f << s;
    }
  }
  putU32(p, hi);
  putU32(p + 4, lo);
}
inline u8 modelType(const u8 *b, u32 n) {
  return n > 8 ? b[8] : 0;
}
inline u32 modelIndex(const u8 *b, u32 n) {
  return n >= 8 ? getU32(b + 4) & 0xffffff : 0;
}

inline bool methodAllowed(u16 m) {  // never 0x0001 (create / dispose)
  switch (m) {
    case 0x0002:
    case 0x0003:
    case 0x0004:
    case 0x0009:
    case 0x000A:
    case 0x000B:
    case 0x000C:
    case 0x000E:
    case 0x0010:
      return true;
  }
  return false;
}

// UTF-8 -> UTF-16BE, at most maxChars characters (cap bytes); U+FFFD for bad bytes, surrogate pairs above U+FFFF
inline u32 utf16be(const char *s, u32 maxChars, u8 *o, u32 cap) {
  u32 n = 0, ch = 0;
  for (u32 i = 0; s[i] && ch < maxChars;) {
    u8 c = (u8)s[i];
    u32 cp = 0xfffd, k = 1;
    if (c < 0x80)
      cp = c;
    else if ((c & 0xe0) == 0xc0) {
      k = 2;
      cp = c & 0x1f;
    } else if ((c & 0xf0) == 0xe0) {
      k = 3;
      cp = c & 0x0f;
    } else if ((c & 0xf8) == 0xf0) {
      k = 4;
      cp = c & 0x07;
    }
    for (u32 j = 1; j < k; j++) {
      u8 d = (u8)s[i + j];
      if ((d & 0xc0) != 0x80) {
        cp = 0xfffd;
        k = 1;
        break;
      }
      cp = cp << 6 | (d & 0x3f);
    }
    i += k;
    if (cp >= 0x10000) {
      if (n + 4 > cap)
        break;
      cp -= 0x10000;
      u32 h = 0xd800 | cp >> 10, l = 0xdc00 | (cp & 0x3ff);
      o[n++] = (u8)(h >> 8);
      o[n++] = (u8)h;
      o[n++] = (u8)(l >> 8);
      o[n++] = (u8)l;
    } else {
      if (n + 2 > cap)
        break;
      o[n++] = (u8)(cp >> 8);
      o[n++] = (u8)cp;
    }
    ch++;
  }
  return n;
}

// ---- a batch of frames (method + body), in one arena ----------------------------------------------------------------------------
enum {
  kMaxFrames = 112,
  kArena = 12288,
  kBody = 1024
};
struct Batch {
  u32 n, used;
  bool bad;
  u16 method[kMaxFrames];
  u32 off[kMaxFrames], len[kMaxFrames];
  u8 data[kArena];
  void clear() {
    n = used = 0;
    bad = false;
  }
  bool add(u16 m, const u8 *b, u32 l) {
    if (n >= kMaxFrames || used + l > kArena) {
      bad = true;
      return false;
    }
    method[n] = m;
    off[n] = used;
    len[n] = l;
    memcpy(data + used, b, l);
    used += l;
    n++;
    return true;
  }
  const u8 *body(u32 i) const {
    return data + off[i];
  }
};

// Replaces the UTF-16BE string at the first FEFF BOM (from body[18]); its length byte sits just before the BOM (2 + 2 * chars + 2).
// *end = the offset right after the new string's NUL. False: no string, or the text does not fit.
inline bool patchText(u8 *b, u32 &n, const char *text, u32 maxChars, u32 *end) {
  for (u32 i = 18; i + 1 < n; i++) {
    if (b[i] != 0xfe || b[i + 1] != 0xff)
      continue;
    u32 slen = i - 1, tail = i + b[slen];
    if (tail > n)
      return false;
    u8 enc[200];
    u32 e = utf16be(text, maxChars, enc, sizeof enc);
    if (2 + e + 2 > 255)
      return false;
    u32 nn = slen + 1 + 2 + e + 2 + (n - tail);
    if (nn > kBody)
      return false;
    u8 t[kBody];
    u32 k = 0;
    memcpy(t, b, slen);
    k = slen;
    t[k++] = (u8)(2 + e + 2);
    t[k++] = 0xfe;
    t[k++] = 0xff;
    memcpy(t + k, enc, e);
    k += e;
    t[k++] = 0;
    t[k++] = 0;
    memcpy(t + k, b + tail, n - tail);
    k += n - tail;
    memcpy(b, t, k);
    n = k;
    putU32(b + 9, n - 17);
    if (end)
      *end = i + 2 + e + 2;
    return true;
  }
  return false;
}

// G series: besides the lane's arrow, its other ways (rg_lane's angles: up to 4 distinct codes) go into the lane model; the order of
// the pairs straight + left [1,6], right + straight [7,1], U-turn + left [8,6] is the G30's own (its native capture). Other cars and
// compositeOff: extraCount stays 0, one arrow a lane as before.
struct Lanes {
  u32 n;
  u8 kind[kLaneMax], arrow[kLaneMax];
  u8 extraCount[kLaneMax], extra[kLaneMax][4];
  u8 hl[kLaneMax];  // CPA Refine 1.1.0: the arrow is the iPhone's highlighted way (the way to take in this lane)
};
inline u32 laneCodes(const Lanes &l, u32 i, u8 *out) {
  out[0] = l.arrow[i];
  u32 n = 1;
  if (gSeries() && !compositeOff())
    for (u32 j = 0; j < l.extraCount[i] && j < 4; ++j)
      out[n++] = l.extra[i][j];
  // CPA Refine 1.1.0 (KakaoNavi, 2026-12-16 13:03 / 13:08 KST: a U-turn + left lane sent as [U-turn, left] showed a left arrow in
  // the HUD): the KOMBI shows a lane's last arrow as its way. The way the iPhone highlights goes last; the G30 capture's three
  // pairs read the same way (straight + left [1,6], right + straight [7,1], U-turn + left [8,6]: the way taken last).
  if (n > 1 && l.hl[i]) {
    u8 h = out[0];
    for (u32 j = 1; j < n; ++j)
      out[j - 1] = out[j];
    out[n - 1] = h;
    return n;
  }
  // Exact order observed in the G30 native capture for these pairs only.
  if (n == 2 && ((out[0] == kStraight && out[1] == kRight) ||
                 (out[0] == kLeft && out[1] == kStraight) ||
                 (out[0] == kLeft && out[1] == kUturnLeft))) {
    u8 t = out[0]; out[0] = out[1]; out[1] = t;
  }
  return n;
}
inline bool sameLaneDirections(const Lanes &a, u32 i, const Lanes &b, u32 j) {
  u8 x[5], y[5];
  u32 nx = laneCodes(a, i, x), ny = laneCodes(b, j, y);
  if (nx != ny) return false;
  // Compare direction sets (order in incoming iAP2 events need not be stable).
  for (u32 k = 0; k < nx; ++k) {
    bool found = false;
    for (u32 q = 0; q < ny; ++q) if (x[k] == y[q]) found = true;
    if (!found) return false;
  }
  return true;
}
inline bool sameLanes(const Lanes &a, const Lanes &b) {
  if (a.n != b.n || a.n > kLaneMax) return false;
  for (u32 i = 0; i < a.n; i++)
    if (a.kind[i] != b.kind[i] || !sameLaneDirections(a, i, b, i)) return false;
  return true;
}
// CPA Refine 1.4.8_Test (the car, 2026-12-26 15:56 KST, KakaoNavi: straight, left + U-turn, left, 4 x straight, right): the G30's KOMBI
// refused every row of 8 lanes (method 0x0010, reply 0x81 / 0x25) and took every row of 3 to 6; 7 never came. So at most kLaneSend go
// out. The owner's rule: only a straight lane between two straight lanes goes (the outer ones, those beside a turn and every lane to
// take stay: which lane turns is what matters); a row still too long after that is not sent, the arrow alone is.
enum {
  kLaneSend = 6
};
inline void fitLanes(Lanes &l) {
  while (l.n > kLaneSend) {
    u32 at = 0;
    for (u32 i = 1; i + 1 < l.n; i++) {
      bool plain = l.kind[i] == kLaneOther;
      for (u32 j = i - 1; j <= i + 1; j++)
        if (l.arrow[j] != kStraight || l.extraCount[j])
          plain = false;
      if (plain)
        at = i;
    }
    if (!at) {
      l.n = 0;
      return;
    }
    for (u32 i = at; i + 1 < l.n; i++) {
      l.kind[i] = l.kind[i + 1];
      l.arrow[i] = l.arrow[i + 1];
      l.extraCount[i] = l.extraCount[i + 1];
      memcpy(l.extra[i], l.extra[i + 1], sizeof l.extra[i]);
      l.hl[i] = l.hl[i + 1];
    }
    l.n--;
  }
}

// ---- the lane model 0x1B (method 0x0010), NBT-AAD's decoding of 126 factory frames -------------------------------------------
//   body = handle | model id (0x1B000000) | 0x1B | len - 17 | 1 | model id | 0x1B | n | lanes | m | boundaries | d0 | d1 | d2 | 0
//   lane = 1 | kind | 1 | count + arrow bytes | 0 (no hint bytes) | 0;  boundary left of each lane + a 0: 0 at the edge / between different
//   arrows, 2 between the same arrow. d0 = d1 = the route position (metres to the destination) where the section starts, d2 its length.
const u32 kLaneModel0 = 0x1B000000;
enum {
  kLaneSectionM = 120,
  kLaneMarginM = 100
};
inline u32 encodeLaneModel(u8 *o, u32 handle, const Lanes &l, u32 d0, u32 d2) {
  u8 body[400];
  u32 k = 0;
  putU32(body + k, kLaneModel0);
  k += 4;
  body[k++] = 0x1B;
  u32 at = k;
  k += 4;
  for (u32 i = 0; i < l.n; i++) {
    body[k++] = 1;
    body[k++] = l.kind[i];
    body[k++] = 1;
    u8 codes[5];
    u32 count = laneCodes(l, i, codes);
    putU32(body + k, count);
    k += 4;
    for (u32 j = 0; j < count; ++j) body[k++] = codes[j];
    putU32(body + k, 0);
    k += 4;
    putU32(body + k, 0);
    k += 4;
  }
  putU32(body + at, k - at - 4);
  putU32(body + k, l.n + 1);
  k += 4;
  for (u32 i = 0; i < l.n; i++)
    body[k++] = i == 0 || !sameLaneDirections(l, i, l, i - 1) ? 0 : 2;
  body[k++] = 0;
  uToF64(body + k, d0);
  k += 8;
  uToF64(body + k, d0);
  k += 8;
  uToF64(body + k, d2);
  k += 8;
  body[k++] = 0;
  u32 n = 0;
  putU32(o + n, handle);
  n += 4;
  putU32(o + n, kLaneModel0);
  n += 4;
  o[n++] = 0x1B;
  putU32(o + n, k);
  n += 4;
  putU32(o + n, 1);
  n += 4;
  memcpy(o + n, body, k);
  n += k;
  return n;
}
// a 0x0F node with its lane-model id list (body[54:58] = byte length, the ids after it) replaced
inline bool withLaneRefs(u8 *b, u32 &n, const u32 *refs, u32 nr) {
  if (modelType(b, n) != 15 || n < 62 || b[21] != 15)
    return false;
  u32 len = getU32(b + 54);
  if (len & 3 || n < 58 + len + 4)
    return false;
  u8 t[kBody];
  u32 k = 54;
  if (54 + 4 + 4 * nr + (n - 58 - len) > kBody)
    return false;
  memcpy(t, b, 54);
  putU32(t + k, 4 * nr);
  k += 4;
  for (u32 i = 0; i < nr; i++) {
    putU32(t + k, refs[i]);
    k += 4;
  }
  memcpy(t + k, b + 58 + len, n - 58 - len);
  k += n - 58 - len;
  memcpy(b, t, k);
  n = k;
  putU32(b + 9, n - 17);
  return true;
}

// ---- the route graph --------------------------------------------------------------------------------------------------------
struct Graph {
  u32 handle;
  int bar;  // bar: the red distance bar, 255 hidden (without a BMW route its percentage means nothing)
  int posFrame;
  u32 tmplPos;  // the template's 0x11 destination info with the car position (4132 m), -1 = none
  bool anchor;
  u32 m0, span;  // maneuver 0's route position and the section span of the last graph with lanes

  void init(u32 h = 0xC8, int barPct = 255) {
    handle = h;
    bar = barPct;
    posFrame = -1;
    tmplPos = 0;
    anchor = false;
    m0 = span = 0;
    for (u32 i = 0; i < T::phase_b_count; i++) {
      const T::Frame &t = T::phase_b[i];
      if (t.method != 0x0009 || t.len < 30 || t.body[8] != 17)
        continue;
      u32 p = f64ToU(t.body + 22);
      if (p) {
        posFrame = (int)i;
        tmplPos = p;
      }
    }
  }

  // maneuver 0's fields in one frame (b, n: a copy of a template body). dist 0 = keep the template's; unit < 0 = keep its unit byte.
  bool patch(u16 m, u8 *b, u32 &n, int dir, const char *road, const char *dist, int unit) const {
    putU32(b, handle);
    if ((m != 0x000A && m != 0x0003) || modelIndex(b, n) != 0)
      return true;
    u8 t = modelType(b, n);
    if (m == 0x000A && t == 15) {
      if (n <= 33 || b[21] != 15)
        return false;
      b[33] = (u8)dir;
    } else if (m == 0x000A && t == 29) {
      if (bar >= 0) {
        if (n <= 22 || b[21] != 29 || (b[22] != 0 && b[22] != 100 && b[22] != bar))
          return false;
        b[22] = (u8)bar;
      }
      if (dist && dist[0]) {
        u32 end = 0;
        if (!patchText(b, n, dist, 8, &end))
          return false;
        if (unit >= 0) {
          if (end >= n || (b[end] != 0x01 && b[end] != 0x05))
            return false;
          b[end] = (u8)unit;
        }
      }
    } else if (m == 0x0003 && t == 3 && road && road[0]) {
      if (!patchText(b, n, road, 40, 0))
        return false;
    }
    return true;
  }

  // (d0, d2) of maneuver 0's junction section at route position p0: it ends at the maneuver and starts kLaneMarginM before the car
  // position claimed (p0 + span)
  void laneSection(u32 p0, u32 &d0, u32 &d2) {
    u32 sp = tmplPos > p0 ? tmplPos - p0 : kLaneSectionM;
    anchor = true;
    m0 = p0;
    span = sp;
    d0 = p0 + sp + kLaneMarginM;
    d2 = sp + kLaneMarginM;
  }

  // The whole route-start graph (97 frames in factory order; 93 + 1 with lanes) with maneuver 0 patched
  bool start(int dir, const char *road, const char *dist, int unit, const Lanes *lanes, Batch &out) {
    out.clear();
    bool withLanes = lanes && lanes->n, hasPos = false;
    if (!withLanes && gSeries())
      anchor = false;
    u32 pos = 0;
    static u8 b[kBody], lm[kBody];
    for (u32 i = 0; i < T::phase_b_count; i++) {
      const T::Frame &t = T::phase_b[i];
      if (t.len > kBody)
        return false;
      u32 n = (u32)t.len;
      memcpy(b, t.body, n);
      if (!patch(t.method, b, n, dir, road, dist, unit))
        return false;
      if (withLanes) {
        if (t.method == 0x0010)
          continue;  // the template's own lane models
        if (t.method == 0x000A && modelType(b, n) == 29 && modelIndex(b, n) == 0 && n >= 31) {
          pos = f64ToU(b + 23);
          hasPos = true;
        }
        if (t.method == 0x000A && modelType(b, n) == 15) {
          if (modelIndex(b, n) == 0) {
            if (!hasPos)
              return false;
            u32 d0, d2;
            laneSection(pos, d0, d2);
            out.add(0x0010, lm, encodeLaneModel(lm, handle, *lanes, d0, d2));
            u32 ours = kLaneModel0;
            if (!withLaneRefs(b, n, &ours, 1))
              return false;
          } else if (n >= 58 && getU32(b + 54)) {
            if (!withLaneRefs(b, n, 0, 0))
              return false;
          }
        }
      } else if (gSeries() && t.method == 0x000A && modelType(b, n) == 15 && n >= 58 && getU32(b + 54)) {
        // G series, no row: the template's maneuver keeps no reference to the template's own lanes (they could show again)
        if (!withLaneRefs(b, n, 0, 0))
          return false;
      }
      out.add(t.method, b, n);
    }
    return !out.bad;
  }

  // In-place update of maneuver 0 on a route already shown: the factory's own maneuver-0 update block (text resource .. state 2)
  bool maneuver(int dir, const char *road, const char *dist, int unit, const Lanes *lanes, Batch &all, Batch &out) {
    out.clear();
    if (!start(dir, road, dist, unit, lanes, all))
      return false;
    u32 from = all.n;
    for (u32 i = 0; i < all.n; i++)
      if (all.method[i] == 0x0003 && modelType(all.body(i), all.len[i]) == 3 && modelIndex(all.body(i), all.len[i]) == 0)
        from = i;
    bool desc = false, dist0 = false;
    for (u32 i = from; i < all.n; i++) {
      const u8 *b = all.body(i);
      u32 n = all.len[i];
      out.add(all.method[i], b, n);
      if (all.method[i] == 0x000A && modelIndex(b, n) == 0) {
        desc = desc || modelType(b, n) == 15;
        dist0 = dist0 || modelType(b, n) == 29;
      }
      if (all.method[i] == 0x0009 && modelType(b, n) == 33)
        break;  // state 2 closes the block
    }
    if (!desc || !dist0 || !out.n || out.method[out.n - 1] != 0x0009 || out.bad) {
      out.clear();
      return false;
    }
    return true;
  }

  // one distance update: the template's last maneuver-0 ManeuverDistance frame, patched
  bool distance(const char *dist, int unit, Batch &out) const {
    out.clear();
    static u8 b[kBody];
    for (u32 i = T::phase_b_count; i-- > 0;) {
      const T::Frame &t = T::phase_b[i];
      if (t.method != 0x000A || t.len > kBody)
        continue;
      u32 n = (u32)t.len;
      memcpy(b, t.body, n);
      if (modelType(b, n) != 29 || modelIndex(b, n) != 0)
        continue;
      if (!patch(0x000A, b, n, 0, 0, dist, unit))
        return false;
      return out.add(0x000A, b, n);
    }
    return false;
  }

  // one 0x11 destination info carrying the car's route position (the KOMBI re-checks the lane section on each)
  bool position(u32 posM, Batch &out) const {
    out.clear();
    if (posFrame < 0)
      return false;
    const T::Frame &t = T::phase_b[posFrame];
    u8 b[kBody];
    u32 n = (u32)t.len;
    memcpy(b, t.body, n);
    putU32(b, handle);
    uToF64(b + 22, posM);
    return out.add(t.method, b, n);
  }
  // the route position for the lane feed: maneuver 0 + the metres to it, kept inside the last lane section
  bool feedPosition(bool hasStep, u32 stepM, u32 &pos) const {
    if (!anchor)
      return false;
    pos = m0 + (!hasStep || stepM > span ? span : stepM);
    return true;
  }

  // the factory cancel (guidance state 7 -> 5 -> 0, empty maneuver list, init, destination clear); state0: only its state-0 frame
  void cancel(Batch &out, bool state0Only = false) const {
    out.clear();
    u8 b[kBody];
    for (u32 i = 0; i < T::cancel_count; i++) {
      const T::Frame &t = T::cancel[i];
      u32 n = (u32)t.len;
      memcpy(b, t.body, n);
      putU32(b, handle);
      if (state0Only && !(t.method == 0x0009 && n > 30 && b[30] == 0))
        continue;
      out.add(t.method, b, n);
    }
  }
};

// ---- SOME/IP over TCP --------------------------------------------------------------------------------------------------------
// The socket calls: in the HMI from libsocket (looked up, so the plugin has no new imports and an absent library only disables this).
// Constants as QNX 6.5's io-pkt (BSD), which the Mac shares except O_NONBLOCK.
#ifdef KOMBI_HOST
struct Sock {
  bool ok = true;
  int socket_(int a, int b, int c) {
    return ::socket(a, b, c);
  }
  int connect_(int f, const void *a, unsigned l) {
    return ::connect(f, (const sockaddr *)a, l);
  }
  long send_(int f, const void *b, unsigned long n, int fl) {
    return ::send(f, b, n, fl);
  }
  long recv_(int f, void *b, unsigned long n, int fl) {
    return ::recv(f, b, n, fl);
  }
  int setsockopt_(int f, int l, int o, const void *v, unsigned n) {
    return ::setsockopt(f, l, o, v, n);
  }
  int getsockopt_(int f, int l, int o, void *v, unsigned *n) {
    socklen_t k = *n;
    int r = ::getsockopt(f, l, o, v, &k);
    *n = k;
    return r;
  }
  int getpeername_(int f, void *a, unsigned *n) {
    socklen_t k = *n;
    int r = ::getpeername(f, (sockaddr *)a, &k);
    *n = k;
    return r;
  }
  bool load() {
    return true;
  }
};
enum {
  kNonblock = O_NONBLOCK
};
struct Tv {
  struct timeval t;
  void set(u32 ms) {
    t.tv_sec = ms / 1000;
    t.tv_usec = (ms % 1000) * 1000;
  }
};
inline void sleepMs(u32 ms) {
  usleep(ms * 1000);
}
#else
struct Sock {
  bool ok;
  int (*socket_)(int, int, int);
  int (*connect_)(int, const void *, unsigned);
  long (*send_)(int, const void *, unsigned long, int);
  long (*recv_)(int, void *, unsigned long, int);
  int (*setsockopt_)(int, int, int, const void *, unsigned);
  int (*getsockopt_)(int, int, int, void *, unsigned *);
  int (*getpeername_)(int, void *, unsigned *);
  bool load() {
    if (ok)
      return true;
    void *h = 0;  // libsocket.so.3 on NBT Evo (HmiMain3D links it), older QNX .2
    const char *const kLibs[3] = { "libsocket.so.3", "libsocket.so.2", "libsocket.so" };
    for (u32 i = 0; i < 3 && !h; i++)
      h = dlopen(kLibs[i], 0x0002 /* RTLD_NOW */);
    if (!h)
      return false;
    socket_ = (int (*)(int, int, int))dlsym(h, "socket");
    connect_ = (int (*)(int, const void *, unsigned))dlsym(h, "connect");
    send_ = (long (*)(int, const void *, unsigned long, int))dlsym(h, "send");
    recv_ = (long (*)(int, void *, unsigned long, int))dlsym(h, "recv");
    setsockopt_ = (int (*)(int, int, int, const void *, unsigned))dlsym(h, "setsockopt");
    getsockopt_ = (int (*)(int, int, int, void *, unsigned *))dlsym(h, "getsockopt");
    getpeername_ = (int (*)(int, void *, unsigned *))dlsym(h, "getpeername");
    ok = socket_ && connect_ && send_ && recv_ && setsockopt_ && getsockopt_ && getpeername_;
    return ok;
  }
};
enum {
  kNonblock = 0x80
};  // QNX O_NONBLOCK
struct Tv {
  struct {
    long sec, usec;
  } t;
  void set(u32 ms) {
    t.sec = (long)(ms / 1000);
    t.usec = (long)(ms % 1000) * 1000;
  }
};
inline void sleepMs(u32 ms) {
  usleep(ms * 1000);
}
#endif
#ifdef KOMBI_HOST
// the tests' host: its own values (the Mac's are QNX's; Linux's differ)
enum {
  kAfInet = AF_INET,
  kSockStream = SOCK_STREAM,
  kSolSocket = SOL_SOCKET,
  kSoSndTimeo = SO_SNDTIMEO,
  kSoRcvTimeo = SO_RCVTIMEO,
  kSoError = SO_ERROR,
  kIpprotoTcp = IPPROTO_TCP,
  kTcpNodelay = TCP_NODELAY,
  kMsgPeek = MSG_PEEK,
  kMsgDontwait = MSG_DONTWAIT,
  kFGetfl = F_GETFL,
  kFSetfl = F_SETFL
};
#else
enum {
  kAfInet = 2,
  kSockStream = 1,
  kSolSocket = 0xffff,
  kSoSndTimeo = 0x1005,
  kSoRcvTimeo = 0x1006,
  kSoError = 0x1007,
  kIpprotoTcp = 6,
  kTcpNodelay = 1,
  kMsgPeek = 0x2,
  kMsgDontwait = 0x80,
  kFGetfl = 3,
  kFSetfl = 4
};
#endif
#if defined(KOMBI_HOST) && defined(__linux__)
struct SockAddr {
  u16 family;  // Linux sockaddr_in: no length byte, a 16-bit family
  u8 port[2];
  u8 addr[4];
  u8 zero[8];
  void setFamily() {
    family = kAfInet;
  }
};
#else
struct SockAddr {
  u8 len, family;
  u8 port[2];
  u8 addr[4];
  u8 zero[8];
  void setFamily() {
    len = sizeof *this;
    family = kAfInet;
  }
};  // BSD sockaddr_in (QNX and the Mac)
#endif

const u16 kClientId = 0x7E01;  // our own SOME/IP client id (NBT-AAD's); the factory head unit uses its own
enum {
  kMaxReply = 4096,
  kMaxCookies = 4
};

struct Client {
  Sock s;
  u8 ip[4];
  u16 port;
  u32 timeoutMs;
  int fd;
  u16 session;
  char detail[96];
  bool frType40Reject; // exact matching error from the observed graph frame only

  void init(const u8 *addr = 0, u16 p = 30502, u32 tmo = 3000) {
    static const u8 kDef[4] = { 160, 48, 199, 96 };
    memcpy(ip, addr ? addr : kDef, 4);
    port = p;
    timeoutMs = tmo;
    fd = -1;
    session = 0;
    detail[0] = 0;
    frType40Reject = false;
  }
  void why(const char *t) {
    u32 i = 0;
    while (t[i] && i + 1 < sizeof detail) {
      detail[i] = t[i];
      i++;
    }
    detail[i] = 0;
  }
  void closeFd() {
    if (fd >= 0)
      close(fd);
    fd = -1;
  }
  u16 next() {
    session = (u16)(session == 0xfffe ? 1 : session + 1);
    return session;
  }

  // A TCP connection within ms: non-blocking connect, then getpeername until it is connected (no poll(): its flags differ per system)
  int connectFd(u32 ms) {
    if (!s.load()) {
      why("no socket library");
      return -1;
    }
    int f = s.socket_(kAfInet, kSockStream, 0);
    if (f < 0) {
      why("socket failed");
      return -1;
    }
    int fl = fcntl(f, kFGetfl, 0);
    fcntl(f, kFSetfl, fl | kNonblock);
    SockAddr a;
    memset(&a, 0, sizeof a);
    a.setFamily();
    a.port[0] = (u8)(port >> 8);
    a.port[1] = (u8)port;
    memcpy(a.addr, ip, 4);
    s.connect_(f, &a, sizeof a);
    bool up = false;
    for (u32 t = 0; t <= ms; t += 20) {
      SockAddr p;
      unsigned pl = sizeof p;
      if (s.getpeername_(f, &p, &pl) == 0) {
        up = true;
        break;
      }
      int err = 0;
      unsigned el = sizeof err;
      if (s.getsockopt_(f, kSolSocket, kSoError, &err, &el) == 0 && err)
        break;
      sleepMs(20);
    }
    if (!up) {
      close(f);
      why("connect failed or timed out");
      return -1;
    }
    fcntl(f, kFSetfl, fl & ~kNonblock);
    Tv tv;
    tv.set(timeoutMs);
    s.setsockopt_(f, kSolSocket, kSoRcvTimeo, &tv.t, sizeof tv.t);
    s.setsockopt_(f, kSolSocket, kSoSndTimeo, &tv.t, sizeof tv.t);
    int one = 1;
    s.setsockopt_(f, kIpprotoTcp, kTcpNodelay, &one, sizeof one);
    return f;
  }
  // Is the KOMBI's guidance port there? (detection; the connection is closed again)
  bool probe(u32 ms) {
    int f = connectFd(ms);
    if (f < 0)
      return false;
    close(f);
    return true;
  }

  bool sendAll(int f, const u8 *p, u32 n) {
    while (n) {
      long w = s.send_(f, p, n, 0);
      if (w <= 0)
        return false;
      p += w;
      n -= (u32)w;
    }
    return true;
  }
  bool recvExact(int f, u8 *p, u32 n) {
    while (n) {
      long r = s.recv_(f, p, n, 0);
      if (r <= 0)
        return false;
      p += r;
      n -= (u32)r;
    }
    return true;
  }
  // one message (16-byte header + payload); 0 ok, 1 connection problem, 2 bad length
  int readMessage(int f, u8 *m, u32 &n) {
    if (!recvExact(f, m, 16))
      return 1;
    u32 len = getU32(m + 4);
    if (len < 8 || len + 8 > kMaxReply)
      return 2;
    n = len + 8;
    return len > 8 && !recvExact(f, m + 16, len - 8) ? 1 : 0;
  }
  static bool isCookie(const u8 *m) {
    return m[0] == 0xff && m[1] == 0xff && m[2] == 0x80 && m[3] == 0x00;
  }
  // queued KOMBI messages (magic cookies while idle) dropped before a request; false = the connection is unusable
  bool drain() {
    for (;;) {
      u8 h[16];
      long r = s.recv_(fd, h, 16, kMsgPeek | kMsgDontwait);
      if (r == 0) {
        why("connection closed by the KOMBI");
        return false;
      }
      if (r < 0)
        return true;  // nothing waiting
      static u8 m[kMaxReply];
      u32 n;
      if (readMessage(fd, m, n)) {
        why("drain failed");
        return false;
      }
    }
  }
  // one request and its reply (cookies skipped). false + rejected: the KOMBI answered with something other than a matching E_OK
  bool sendFrame(int f, u16 method, const u8 *body, u32 len, u16 sess, bool &rejected) {
    rejected = false;
    if (!methodAllowed(method)) {
      rejected = true;
      why("method not whitelisted");
      return false;
    }
    static u8 req[16 + kBody + 16];
    if (len > kBody) {
      rejected = true;
      why("frame too long");
      return false;
    }
    req[0] = 0xB0;
    req[1] = 0x06;
    req[2] = (u8)(method >> 8);
    req[3] = (u8)method;
    putU32(req + 4, 8 + len);
    req[8] = (u8)(kClientId >> 8);
    req[9] = (u8)kClientId;
    req[10] = (u8)(sess >> 8);
    req[11] = (u8)sess;
    req[12] = 1;
    req[13] = 1;
    req[14] = 0;
    req[15] = 0;
    memcpy(req + 16, body, len);
    if (g_d1_frame) g_d1_frame("TX_ATTEMPT", method, sess, body, len);
    if (!sendAll(f, req, 16 + len)) {
      if (g_d1_frame) g_d1_frame("TX_FAIL", method, sess, 0, 0);
      why("send failed");
      return false;
    }
    if (g_d1_frame) g_d1_frame("TX_SENT", method, sess, 0, 0);
    static u8 m[kMaxReply];
    u32 n = 0;
    for (u32 c = 0;; c++) {
      int e = readMessage(f, m, n);
      if (e == 1) {
        if (g_d1_frame) g_d1_frame("RX_MISSING", method, sess, 0, 0);
        why("no reply / connection closed");
        return false;
      }
      if (e == 2) {
        if (g_d1_frame) g_d1_frame("RX_INVALID", method, sess, 0, 0);
        why("invalid SOME/IP length");
        return false;
      }
      if (!isCookie(m))
        break;
      if (c >= kMaxCookies) {
        if (g_d1_frame) g_d1_frame("RX_COOKIES_ONLY", method, sess, 0, 0);
        why("only magic cookies received");
        return false;
      }
    }
    u16 svc = (u16)(m[0] << 8 | m[1]), rm = (u16)(m[2] << 8 | m[3]), cid = (u16)(m[8] << 8 | m[9]), rs = (u16)(m[10] << 8 | m[11]);
    if (svc != 0xB006 || rm != method || cid != kClientId || rs != sess || m[14] != 0x80 || m[15] != 0x00) {
      rejected = true;
      frType40Reject = svc == 0xB006 && rm == method && cid == kClientId && rs == sess &&
          m[12] == 1 && m[13] == 1 && m[14] == 0x81 && m[15] == 0x26 &&
          method == 0x000e && modelType(body,len) == 40 && modelIndex(body,len) == 3;
      if (g_d1_frame) g_d1_frame("RX_REJECT", method, sess, m, n);
      why("reply is not a matching E_OK");
      return false;
    }
    if (g_d1_frame) g_d1_frame("RX_OK", method, sess, m, n);
    return true;
  }
  enum Result {
    kOk = 0,
    kLink = 1,
    kRejected = 2
  };
  // the frames in order on the persistent connection; a connection error gets one reconnect and that frame again (idempotent updates)
  Result send(const Batch &b, bool noLinkRetry = false) {
    frType40Reject = false;
    for (u32 i = 0; i < b.n; i++) {
      bool done = false;
      const int tries = noLinkRetry ? 1 : 2;
      for (int attempt = 1; attempt <= tries && !done; attempt++) {
        if (fd < 0 && (fd = connectFd(timeoutMs)) < 0) {
          if (attempt == tries)
            return kLink;
          continue;
        }
        bool rej = false;
        if (drain() && sendFrame(fd, b.method[i], b.body(i), b.len[i], next(), rej)) {
          done = true;
          break;
        }
        if (rej)
          return kRejected;
        closeFd();
        if (attempt == tries)
          return kLink;
      }
    }
    return kOk;
  }
  bool runPhase(const Batch &b, u16 s0) {
    int f = connectFd(timeoutMs);
    if (f < 0)
      return false;
    bool ok = true;
    for (u32 i = 0; i < b.n && ok; i++) {
      bool rej;
      ok = sendFrame(f, b.method[i], b.body(i), b.len[i], (u16)(s0 + i), rej);
    }
    close(f);
    return ok;
  }
  // FR-01: require all existing cancel frames to be acknowledged, no state-0 shortcut.
  bool frCancelFull(const Graph &g) {
    static Batch full;
    g.cancel(full);
    closeFd();
    return full.n && runPhase(full, 400);
  }
  // the factory cancel on a fresh connection, else its state-0 frame alone
  bool cancel(const Graph &g) {
    static Batch full, s0;
    g.cancel(full);
    g.cancel(s0, true);
    closeFd();
    return runPhase(full, 400) || runPhase(s0, 500);
  }
};

// ---- what the cluster shows: NBT-AAD's display driver (j29_display.cpp) for the iPhone's guidance ---------------------------
struct Man {
  int dir;
  u32 laneEpoch; // Ethernet route boundary, even if the phone reuses the maneuver index
  u32 lpGeneration, lpLaneId; // LP-08: evidence metadata, not graph content
  u32 index;  // the iPhone's maneuver index (1.6.3: another arrow or street on the same maneuver waits for kManTicks ticks)
  int unit;
  char road[96];
  char dist[16];
  Lanes lanes;
  bool hasStep;
  bool roadFb;  // the street is the car's current road (the maneuver names none): a change of it alone redraws nothing
  u32 metres;
};

inline void copyText(char *d, u32 cap, const char *s) {
  u32 i = 0;
  while (s[i] && s[i] != '\n' && i + 1 < cap) {
    d[i] = s[i];
    i++;
  }
  d[i] = 0;
}
// ---- the street, made to fit the windscreen HUD (1.3.5) ----------------------------------------------------------------------
// The KOMBI draws the street in its own font, in the cluster and in the windscreen HUD. The guidance service takes the text alone
// (TextResource 0x03: a language tag and a UTF-16 string; no font, no size, no second text for the HUD), and the HUD's field is the
// narrower one: it cuts the end off at its right edge (ghackt, J29 / A90: 1.2.9 with up to 40 characters; 1.3.3 with "Exit 104  ..."
// lines of up to 22). How wide the field is has not been published (BMW: the HUD "can only show a certain number of text characters"),
// so the street is fitted by its width, not its length: in the advance widths of a grotesque sans like the KOMBI's (Helvetica's,
// 1/1000 em: a digit 556, "i" 222, "W" 944), into a field g_roadDigits digits wide less half a digit for the KOMBI font's own widths.
// g_roadDigits: the file kombi_road_max (8..60, rgkombi.cpp): the whole digits the HUD shows of kombi_road_ruler's row; 0 =
// kRoadDigits. 1.3.3 sent up to 16.7 digits ("Exit 104  Main Street"), and those were cut off.
const u32 kDigitW = 556;
const u32 kRoadDigits = 14;
const u32 kRoadMinW = 4 * kDigitW;  // the least room for a road after an exit number
u32 g_roadDigits = 0;
bool g_ruler = false;  // kombi_road_ruler: this row instead of every street, to count how many digits the HUD shows whole
const char kRuler[] = "1234567890123456789012345678901234567890";
inline u32 roadWidth() {
  return (g_roadDigits ? g_roadDigits : kRoadDigits) * kDigitW - kDigitW / 2;
}
// The advance width of the character that starts with byte c (UTF-8): ASCII from the table, other letters 600, CJK and symbols 1000,
// a continuation byte 0
inline u32 leadW(u8 c) {
  static const u16 kW[95] = {
    278,  278, 355, 556, 556, 889, 667, 222, 333, 333, 389, 584, 278, 333, 278, 278,  // space ! " # $ % & ' ( ) * + , - . /
    556,  556, 556, 556, 556, 556, 556, 556, 556, 556, 278, 278, 584, 584, 584, 556,  // 0-9 : ; < = > ?
    1015, 667, 667, 722, 722, 667, 611, 778, 722, 278, 500, 667, 556, 833, 722, 778,  // @ A-O
    667,  778, 722, 667, 611, 722, 667, 944, 667, 667, 611, 278, 278, 278, 469, 556,  // P-Z [ \ ] ^ _
    222,  556, 556, 500, 556, 556, 278, 556, 556, 222, 222, 500, 222, 833, 556, 556,  // ` a-o
    556,  556, 333, 500, 278, 556, 500, 722, 500, 500, 500, 334, 260, 334, 584,       // p-z { | } ~
  };
  if (c >= 0x20 && c < 0x7f)
    return kW[c - 0x20];
  return c < 0xc0 ? 0 : c < 0xe0 ? 600 : 1000;
}
// the width of n bytes of UTF-8 text, in 1/1000 em
inline u32 textW(const char *s, u32 n) {
  u32 w = 0;
  for (u32 i = 0; i < n; i++)
    w += leadW((u8)s[i]);
  return w;
}
inline u32 zlen(const char *s) {
  u32 n = 0;
  while (s[n])
    n++;
  return n;
}
// The short forms USPS writes in addresses (Publication 28): the street suffixes as ghackt listed them for 1.3.5, with Route and
// Turnpike; the directions; and the words that also stand in front of a name. Matched as whole words in any case. WAY, LOOP, MALL,
// OVAL, PARK, ROW, RUN and SPUR are their own short forms and stay as the iPhone writes them.
const char *const kSuffix[][2] = {
  { "Avenue", "AVE" },     { "Boulevard", "BLVD" }, { "Circle", "CIR" },       { "Court", "CT" },         { "Drive", "DR" },
  { "Lane", "LN" },        { "Place", "PL" },       { "Road", "RD" },          { "Square", "SQ" },        { "Street", "ST" },
  { "Terrace", "TER" },    { "Alley", "ALY" },      { "Beach", "BCH" },        { "Bend", "BND" },         { "Bluff", "BLF" },
  { "Bottom", "BTM" },     { "Bridge", "BRG" },     { "Brook", "BRK" },        { "Burg", "BG" },          { "Bypass", "BYP" },
  { "Causeway", "CSWY" },  { "Center", "CTR" },     { "Canyon", "CYN" },       { "Cape", "CPE" },         { "Crossing", "XING" },
  { "Crest", "CRST" },     { "Creek", "CRK" },      { "Crescent", "CRES" },    { "Dale", "DL" },          { "Dam", "DM" },
  { "Divide", "DV" },      { "Estate", "EST" },     { "Expressway", "EXPY" },  { "Extension", "EXT" },    { "Falls", "FLS" },
  { "Ferry", "FRY" },      { "Field", "FLD" },      { "Fort", "FT" },          { "Freeway", "FWY" },      { "Garden", "GDN" },
  { "Gateway", "GTWY" },   { "Glen", "GLN" },       { "Grove", "GRV" },        { "Harbor", "HBR" },       { "Heights", "HTS" },
  { "Highway", "HWY" },    { "Hill", "HL" },        { "Hollow", "HOLW" },      { "Inlet", "INLT" },       { "Island", "IS" },
  { "Junction", "JCT" },   { "Key", "KY" },         { "Knoll", "KNL" },        { "Lake", "LK" },          { "Landing", "LNDG" },
  { "Light", "LGT" },      { "Lock", "LCK" },       { "Manor", "MNR" },        { "Meadow", "MDW" },       { "Mill", "ML" },
  { "Mission", "MSN" },    { "Mount", "MT" },       { "Mountain", "MTN" },     { "Neck", "NCK" },         { "Orchard", "ORCH" },
  { "Parkway", "PKWY" },   { "Point", "PT" },       { "Port", "PRT" },         { "Prairie", "PR" },       { "Ranch", "RNCH" },
  { "Rapids", "RPDS" },    { "Rest", "RST" },       { "Ridge", "RDG" },        { "River", "RIV" },        { "Shoal", "SHL" },
  { "Shore", "SHR" },      { "Spring", "SPG" },     { "Springs", "SPGS" },     { "Station", "STA" },      { "Stravenue", "STRA" },
  { "Stream", "STRM" },    { "Summit", "SMT" },     { "Trace", "TRCE" },       { "Trail", "TRL" },        { "Trailer", "TRLR" },
  { "Tunnel", "TNL" },     { "Route", "RTE" },      { "Turnpike", "TPKE" },
};
const char *const kDirection[][2] = {
  { "North", "N" },      { "South", "S" },      { "East", "E" },      { "West", "W" },      { "Northeast", "NE" }, { "Northwest", "NW" },
  { "Southeast", "SE" }, { "Southwest", "SW" }, { "Northbound", "NB" }, { "Southbound", "SB" }, { "Eastbound", "EB" },
  { "Westbound", "WB" },
};
const char *const kPrefix[][2] = { { "Mount", "MT" }, { "Fort", "FT" }, { "Point", "PT" }, { "Saint", "St" } };
// w[0..n) is s, ASCII letters in any case
inline bool wordIs(const char *w, u32 n, const char *s) {
  u32 i = 0;
  for (; i < n && s[i]; i++) {
    u8 a = (u8)w[i], b = (u8)s[i];
    if (a >= 'A' && a <= 'Z')
      a = (u8)(a + 32);
    if (b >= 'A' && b <= 'Z')
      b = (u8)(b + 32);
    if (a != b)
      return false;
  }
  return i == n && !s[i];
}
template <u32 N> inline int findWord(const char *const (&tab)[N][2], const char *w, u32 n) {
  for (u32 i = 0; i < N; i++)
    if (wordIs(w, n, tab[i][0]))
      return (int)i;
  return -1;
}
// The short form of w[0..n) in tab, if it is narrower than the word: PRT is wider than Port, CRST than Crest, INLT than Inlet, TRCE
// than Trace, and HOLW as wide as Hollow; those words stay. 0 = none.
template <u32 N> inline const char *shortOf(const char *const (&tab)[N][2], const char *w, u32 n) {
  int i = findWord(tab, w, n);
  return i >= 0 && textW(tab[i][1], zlen(tab[i][1])) < textW(w, n) ? tab[i][1] : 0;
}
inline bool isDirection(const char *w, u32 n) {
  for (u32 i = 0; i < sizeof kDirection / sizeof kDirection[0]; i++)
    if (wordIs(w, n, kDirection[i][0]) || wordIs(w, n, kDirection[i][1]))
      return true;
  return false;
}
// words 0..nw-1 joined by single spaces, each in its short form if it has one; ends[i] = where word i ends. Bytes written (< cap).
inline u32 joinWords(const char *const *w, const u32 *wl, const char *const *rep, u32 nw, char *t, u32 cap, u32 *ends) {
  u32 n = 0;
  for (u32 i = 0; i < nw; i++) {
    const char *s = rep[i] ? rep[i] : w[i];
    u32 l = rep[i] ? zlen(rep[i]) : wl[i];
    if (n && n + 1 < cap)
      t[n++] = ' ';
    for (u32 q = 0; q < l && n + 1 < cap; q++)
      t[n++] = s[q];
    ends[i] = n;
  }
  t[n] = 0;
  return n;
}
// The street made to fit in width (1/1000 em, textW); out holds cap bytes. A street that fits is sent as the iPhone wrote it (its
// spaces made single). A wider one is shortened the way USPS writes addresses, as far as it takes:
//   1. the street suffix (the last word that is not a direction, a number or one or two letters: "Highway 101" HWY 101, "Fifth
//      Avenue South" Fifth AVE S) and the directions (North N, Westbound WB; not one that is the name itself: "North Avenue" North AVE)
//   2. the words that also stand in front of a name, wherever they are (Mount MT, Fort FT, Point PT, Saint St), and every direction
//   3. trailing words dropped, never below the first word that is not a direction ("N Martin")
//   4. what is left cut after its last character that fits
// the words of in, at most 24, split at spaces; with slashes also at '/', each '/' a word of its own ("N/Port" -> N / Port)
inline u32 splitWords(const char *in, bool slashes, const char **w, u32 *wl, const char **rep) {
  u32 nw = 0;
  for (const char *p = in; nw < 24;) {
    while (*p == ' ')
      p++;
    if (!*p || *p == '\n')
      break;
    u32 l = 0;
    if (slashes && *p == '/')
      l = 1;
    else
      while (p[l] && p[l] != ' ' && p[l] != '\n' && !(slashes && p[l] == '/'))
        l++;
    w[nw] = p;
    wl[nw] = l;
    rep[nw++] = 0;
    p += l;
  }
  return nw;
}
// stages 1 and 2 below (the short forms), on words that do not fit width: rep set, t joined; *suf_ = the suffix word, -1 = none
inline u32 shortForms(const char *const *w, const u32 *wl, const char **rep, u32 nw, char *t, u32 cap, u32 *ends, u32 width,
                      int *suf_) {
  int suf = -1;
  for (int i = (int)nw - 1; i >= 0; i--) {
    if (wl[i] <= 2 || (w[i][0] >= '0' && w[i][0] <= '9') || isDirection(w[i], wl[i]))
      continue;
    if (findWord(kSuffix, w[i], wl[i]) >= 0) {  // the suffix, even one that stays (Port): it is not the name
      rep[i] = shortOf(kSuffix, w[i], wl[i]);
      suf = i;
    }
    break;
  }
  u32 names = 0;
  for (u32 i = 0; i < nw; i++)
    names += (int)i != suf && !isDirection(w[i], wl[i]);
  for (u32 i = 0; i < nw && names; i++)
    if (const char *a = shortOf(kDirection, w[i], wl[i]))
      rep[i] = a;
  u32 n = joinWords(w, wl, rep, nw, t, cap, ends);
  if (textW(t, n) > width) {
    for (u32 i = 0; i < nw; i++) {
      if (!rep[i])
        rep[i] = shortOf(kPrefix, w[i], wl[i]);
      if (!rep[i])
        rep[i] = shortOf(kDirection, w[i], wl[i]);
    }
    n = joinWords(w, wl, rep, nw, t, cap, ends);
  }
  *suf_ = suf;
  return n;
}
// the last bytes of fitRoad / fitExitRoad: t[0..n) into out, never half a character, no trailing space
inline void roadOut(const char *t, u32 n, char *out, u32 cap) {
  if (n >= cap)
    n = cap - 1;
  while (n && ((u8)t[n] & 0xc0) == 0x80)
    n--;
  while (n && t[n - 1] == ' ')
    n--;
  for (u32 i = 0; i < n; i++)
    out[i] = t[i];
  out[n] = 0;
}
// 1.5.10 (bugfinderx issue #2, G30 6WB + HUD in Korea, TMAP, KakaoNavi and Naver Map): Korean signs name several places, "유덕IC /
// 나주,무안" or "여성발전센터, 5.18 자유공원 방면". A Hangul syllable is a full em, nearly two digits, so such a name rarely fits the
// field, and the words went from the end: "유덕IC /" and "여성발전센터," came out, ending on the separator, while "나주,무안" (no
// space after the comma) went as one word. Now the cut may also fall inside a word after a '/', a '·' or a comma (not one between
// digits: "1,200"), a trailing "방면" / "방향" ("toward") goes first when the line is too wide, and the line never ends on a
// separator ('/', ',', '-', '|', '·') or a space: "유덕IC / 나주", "여성발전센터", "유덕IC/나주".
inline bool sepByte(char c) {
  return c == ' ' || c == '/' || c == ',' || c == '-' || c == '|';
}
inline u32 trimSeps(const char *t, u32 n) {  // no separator or space at the end ('·' is c2 b7)
  for (;;) {
    if (n && sepByte(t[n - 1]))
      n--;
    else if (n >= 2 && (u8)t[n - 2] == 0xc2 && (u8)t[n - 1] == 0xb7)
      n -= 2;
    else
      return n;
  }
}
inline bool isToward(const char *w, u32 n) {  // 방면, 방향
  static const char a[] = "\xeb\xb0\xa9\xeb\xa9\xb4", b[] = "\xeb\xb0\xa9\xed\x96\xa5";
  if (n != 6)
    return false;
  bool ea = true, eb = true;
  for (u32 i = 0; i < 6; i++) {
    ea = ea && w[i] == a[i];
    eb = eb && w[i] == b[i];
  }
  return ea || eb;
}
inline void fitRoad(const char *in, char *out, u32 cap, u32 width) {
  const char *w[24], *rep[24];
  u32 wl[24], ends[24], nw = splitWords(in, false, w, wl, rep);
  char t[128];
  u32 n = joinWords(w, wl, rep, nw, t, sizeof t, ends);
  if (textW(t, n) > width || n >= cap) {
    if (nw > 1 && isToward(w[nw - 1], wl[nw - 1]))  // 1.5.10: "... 방면": the places say it
      nw--;
    int suf;
    n = shortForms(w, wl, rep, nw, t, sizeof t, ends, width, &suf);
    u32 first = 1;
    while (first < nw && isDirection(w[first - 1], wl[first - 1]))
      first++;
    u32 least = first > 1 ? ends[first - 2] : 0, best = 0;  // past the leading directions ("N"), which stay with the first word
    // the longest cut that fits: after a word, or (1.5.10) inside one after a '/', a '·' or a comma not between digits
    for (u32 i = least; i <= n; i++) {
      bool word = i == n || t[i] == ' ';
      bool digits = i >= 2 && t[i - 2] >= '0' && t[i - 2] <= '9' && t[i] >= '0' && t[i] <= '9';  // "1,200"
      bool inner = i > 0 && i < n && t[i] != ' ' &&
                   ((t[i - 1] == ',' && !digits) || t[i - 1] == '/' || (i >= 2 && (u8)t[i - 2] == 0xc2 && (u8)t[i - 1] == 0xb7));
      if ((word || inner) && trimSeps(t, i) > least && textW(t, i) <= width)
        best = i;
    }
    if (best) {
      n = trimSeps(t, best);
    } else {  // not even the first word: cut by width, never inside a character
      u32 sum = 0, i = 0;
      for (; i < n; i++) {  // a continuation byte adds 0: the cut falls before a character, never inside one
        u32 cw = leadW((u8)t[i]);
        if (sum + cw > width)
          break;
        sum += cw;
      }
      n = trimSeps(t, i);
    }
  }
  roadOut(t, n, out, cap);
}
// ---- the road on an exit's line (1.5.6) ----------------------------------------------------------------------------------------
// ghackt, J29 / A90: "Exit 104 Port Angeles" came out as "Exit 104  Port": fitRoad drops trailing words down to the first, and the
// first word of a place's name ("Port", "San", "New") says nothing on its own. On an exit's line the road is made of route numbers
// ("I-95", "US-101"), directions ("N") and a place's name, and those go in this order once the short forms (fitRoad's stages 1 and
// 2) are not enough:
//   1. the street suffix, while a word of the name is left ("Jefferson Davis HWY" -> "Jefferson Davis")
//   2. the name's words from its front ("Port Angeles" -> "Angeles", "I-95 N Port Angeles" -> "I-95 N Angeles"); a '/' or a lone
//      '-' between two parts goes with the part it stood next to
//   3. the words from the end ("I-95 N" -> "I-95"), then none: the line is "Exit 104" alone
// A word is never cut, so no part of a name is left that is not a whole word of it. A road that fits is as fitRoad sends it.
inline bool isRoutePart(const char *w, u32 n) {  // a route number: "I-95", "US-101", "SR-16", "101"
  for (u32 i = 0; i < n; i++)
    if (w[i] >= '0' && w[i] <= '9')
      return true;
  return false;
}
inline bool isSep(const char *w, u32 n) {
  return n == 1 && (w[0] == '/' || w[0] == '-' || w[0] == ',' || w[0] == '|');
}
// the kept words joined: a single space between two words, none on either side of a '/'
inline u32 joinKept(const char *const *w, const u32 *wl, const char *const *rep, const bool *keep, u32 nw, char *t, u32 cap) {
  u32 n = 0;
  bool slash = true;  // no space before the first word, nor after a '/'
  for (u32 i = 0; i < nw; i++) {
    if (!keep[i])
      continue;
    const char *s = rep[i] ? rep[i] : w[i];
    u32 l = rep[i] ? zlen(rep[i]) : wl[i];
    bool isSlash = l == 1 && s[0] == '/';
    if (!slash && !isSlash && n + 1 < cap)
      t[n++] = ' ';
    for (u32 q = 0; q < l && n + 1 < cap; q++)
      t[n++] = s[q];
    slash = isSlash;
  }
  t[n] = 0;
  return n;
}
// no separator first, last, or next to another one
inline void tidySeps(const char *const *w, const u32 *wl, bool *keep, u32 nw) {
  int last = -1;  // the last kept word: -1 none, else its index
  for (u32 i = 0; i < nw; i++) {
    if (!keep[i])
      continue;
    if (isSep(w[i], wl[i]) && (last < 0 || isSep(w[last], wl[last])))
      keep[i] = false;
    else
      last = (int)i;
  }
  if (last >= 0 && isSep(w[last], wl[last]))
    keep[last] = false;
}
inline void fitExitRoad(const char *in, char *out, u32 cap, u32 width) {
  const char *w[24], *rep[24];
  u32 wl[24], ends[24], nw = splitWords(in, false, w, wl, rep);
  char t[128];
  u32 n = joinWords(w, wl, rep, nw, t, sizeof t, ends);
  if (textW(t, n) <= width && n < cap) {
    roadOut(t, n, out, cap);
    return;
  }
  nw = splitWords(in, true, w, wl, rep);
  int suf;
  shortForms(w, wl, rep, nw, t, sizeof t, ends, width, &suf);
  bool keep[24], name[24];
  u32 names = 0;
  for (u32 i = 0; i < nw; i++) {  // a word of the name: not a route number, a direction, a separator or the suffix
    keep[i] = true;
    name[i] = (int)i != suf && !isRoutePart(w[i], wl[i]) && !isDirection(w[i], wl[i]) && !isSep(w[i], wl[i]);
    names += name[i];
  }
  n = joinKept(w, wl, rep, keep, nw, t, sizeof t);
  if ((textW(t, n) > width || n >= cap) && suf >= 0 && names) {  // 1: the suffix
    keep[suf] = false;
    n = joinKept(w, wl, rep, keep, nw, t, sizeof t);
  }
  for (u32 i = 0; i < nw && (textW(t, n) > width || n >= cap); i++)  // 2: the name from its front
    if (name[i]) {
      keep[i] = false;
      tidySeps(w, wl, keep, nw);
      n = joinKept(w, wl, rep, keep, nw, t, sizeof t);
    }
  for (int i = (int)nw - 1; i >= 0 && (textW(t, n) > width || n >= cap); i--)  // 3: from the end
    if (keep[i]) {
      keep[i] = false;
      tidySeps(w, wl, keep, nw);
      n = joinKept(w, wl, rep, keep, nw, t, sizeof t);
    }
  roadOut(t, n, out, cap);
}
// iAP2 maneuver types that leave a road at a numbered exit, when the iPhone names one: off ramps (8, 22, 23), keep left / right (13,
// 14), slight left / right (49, 50) and highway changes (51..53)
inline bool exitManeuver(u32 type) {
  return type == 8 || type == 13 || type == 14 || type == 22 || type == 23 || (type >= 49 && type <= 53);
}
// Metres from the distance as shown, the number and the KOMBI unit ("190" m, "0.3" km, "1,200" ft), for a view that has no metres
// (1.5.7): the lane row's position feed (Output::feed) would otherwise put the car at the turn. Whole units and one decimal; a comma
// before three digits groups thousands, else it is the decimal point. No division (ft and yd by a shift).
inline u32 metresOfText(const char *num, int unit) {
  u32 w = 0, t = 0;
  const char *p = num;
  for (;;) {
    if (*p >= '0' && *p <= '9') {
      if (w < 1000000)
        w = w * 10 + (u32)(*p - '0');
      p++;
    } else if (*p == ',' && p[1] >= '0' && p[1] <= '9' && p[2] >= '0' && p[2] <= '9' && p[3] >= '0' && p[3] <= '9' &&
               !(p[4] >= '0' && p[4] <= '9'))
      p++;
    else
      break;
  }
  if ((*p == '.' || *p == ',') && p[1] >= '0' && p[1] <= '9')
    t = (u32)(p[1] - '0');
  switch (unit) {
    case kUnitKm:
      return w * 1000 + t * 100;
    case kUnitMi:
      return w * 1609 + t * 161;
    case kUnitYd:
      return (w * 937) >> 10;  // 0.915 m
    case kUnitFt:
      return (w * 312) >> 10;  // 0.305 m
    default:
      return w;
  }
}

// CPA Refine 1.1.0: unsigned division by shift and subtract (QNX's libc has no __aeabi_uidiv / __aeabi_uidivmod)
inline u32 songDiv(u32 a, u32 b, u32 *rem) {
  u32 q = 0, r = 0;
  for (int i = 31; i >= 0; i--) {
    r = (r << 1) | ((a >> i) & 1);
    if (b && r >= b) {
      r -= b;
      q |= 1u << i;
    }
  }
  if (rem)
    *rem = r;
  return b ? q : 0;
}

// the iPhone's guidance (rgview.h) -> the KOMBI's maneuver: direction, street (fitRoad; never "": the template's own street would
// stay; an exit's number in front), distance number + unit from the iPhone's text ("450 m"; without text whole metres, "0 m"
// with nothing), lanes (none rather than a lane the KOMBI cannot draw)
inline void manOf(const rg_view &v, Man &m) {
  memset(&m, 0, sizeof m);
  m.dir = direction(v.type, v.angle, v.side);
  m.index = v.index;
  m.laneEpoch = v.lane_epoch;
  m.lpGeneration = (!v.transition_pending || v.transition_ready) ? v.lp_generation : 0;
  m.lpLaneId = v.lane_index;
  m.roadFb = v.roadfb != 0;
  u32 width = roadWidth();
  {
    char r[96];
    fitRoad(v.road, r, sizeof r, width);
    copyText(m.road, sizeof m.road, r[0] ? r : " ");
  }
  char num[16] = "", unit[8] = "";
  const char *t = v.dist_s;
  while (*t == ' ')
    t++;
  if (*t) {
    u32 k = 0;
    while (*t && *t != ' ' && k < 8)
      num[k++] = *t++;
    num[k] = 0;
    while (*t == ' ')
      t++;
    copyText(unit, sizeof unit, t);
    m.unit = unitOfText(unit);
    if (m.unit < 0)
      m.unit = unitOf(v.units);
  } else if (v.dist) {
    u32 d = v.dist, k = 0;
    char r[12];
    do {
      r[k++] = (char)('0' + d % 10);
      d /= 10;
    } while (d && k < sizeof r);
    for (u32 i = 0; i < k; i++)
      num[i] = r[k - 1 - i];
    num[k] = 0;
    m.unit = kUnitM;
  }
  if (num[0] < '0' || num[0] > '9') {  // no distance (the arrival, a start marker): "0 m" (with "-" the cluster showed "-m")
    num[0] = '0';
    num[1] = 0;
    m.unit = kUnitM;
  }
  copyText(m.dist, sizeof m.dist, num);
  if (m.unit < 0)
    m.unit = kUnitM;
  // An exit (an off ramp, or a keep / slight / highway change the iPhone gives an exit number): "Exit 23B I-95 N Angeles". The
  // exit number always whole and first, then the road fitted into the width left (none with less than kRoadMinW) by fitExitRoad.
  // 1.5.6: one space after the number, as "Exit 23B I-95 N" is written (two until 1.5.5: a space's room for the name)
  if (v.exitno[0] && exitManeuver(v.type)) {
    char t[96];
    u32 k = 0;
    for (const char *q = "Exit "; *q; q++)
      t[k++] = *q;
    for (const char *q = v.exitno; *q && k < 20; q++)
      t[k++] = *q;
    u32 used = textW(t, k) + leadW(' ');
    if (!v.roadfb && v.road[0] && v.road[0] != ' ' && used + kRoadMinW <= width) {  // the maneuver's road only, not the car's
      char r[96];
      fitExitRoad(v.road, r, sizeof t - k - 1, width - used);
      if (r[0]) {
        t[k++] = ' ';
        for (const char *q = r; *q && k + 1 < sizeof t; q++)
          t[k++] = *q;
      }
    }
    t[k] = 0;
    copyText(m.road, sizeof m.road, t);
  }
  // CPA Refine 1.1.1 (Naver Map, 2026-12-16 19:52 KST: a roundabout, exit angle 180 = the 6 o'clock exit, the owner): the KOMBI has
  // one roundabout picture and no exit in it, so the exit goes before the street as "N시 방향" (angle / 30, 0 = 12, positive =
  // right: 90 = 3, -90 = 9). Only with an angle (the iPhone's field 11, or rghook.c's clock direction from the description);
  // Kakao sends none and keeps the street alone.
  if ((m.dir == kRoundaboutCw || m.dir == kRoundaboutCcw) && v.angle && !(v.exitno[0] && exitManeuver(v.type))) {
    int a = v.angle < -180 ? -180 : v.angle > 180 ? 180 : v.angle;
    int h = (int)songDiv((u32)(a < 0 ? -a : a) + 15, 30, 0);  // to the nearest hour (no division in QNX's libc)
    if (a < 0)
      h = 12 - h;
    if (h <= 0)
      h = 12;
    char t[96];
    u32 k = 0;
    if (h >= 10)
      t[k++] = '1';
    t[k++] = (char)('0' + h % 10);
    for (const char *q = "\xec\x8b\x9c \xeb\xb0\xa9\xed\x96\xa5"; *q; q++)  // "시 방향"
      t[k++] = *q;
    t[k] = 0;
    u32 used = textW(t, k) + leadW(' ');
    if (!v.roadfb && v.road[0] && v.road[0] != ' ' && used + kRoadMinW <= width) {
      char r[96];
      fitRoad(v.road, r, sizeof t - k - 2, width - used);
      if (r[0] && r[0] != ' ') {
        t[k++] = ' ';
        for (const char *q = r; *q && k + 1 < sizeof t; q++)
          t[k++] = *q;
      }
    }
    t[k] = 0;
    copyText(m.road, sizeof m.road, t);
  }
  if (g_ruler)  // kombi_road_ruler: the row of digits whatever the maneuver, to read the HUD's width off it
    copyText(m.road, sizeof m.road, kRuler);
  m.hasStep = true;
  m.metres = v.dist ? v.dist : metresOfText(m.dist, m.unit);  // 1.5.7: the lane row's position never at the turn for want of it
  if (v.nl && v.nl <= kLaneMax) {
    m.lanes.n = v.nl;
    for (u32 i = 0; i < v.nl; i++) {
      const rg_lane &L = v.lanes[i];
      int a = L.hl != 1000 ? L.hl : L.na ? L.ang[0] : 1000;
      if (gSeries() ? a < -180 || a > 180 : a == 1000) {
        m.lanes.n = 0;
        break;
      }
      m.lanes.kind[i] = L.status ? kLaneTake : kLaneOther;
      m.lanes.arrow[i] = (u8)laneArrow(a);
      m.lanes.hl[i] = L.hl != 1000;
      // G series: every way the lane has, not only the highlighted (or first) one; the highlight stays the lane's own arrow
      for (u32 j = 0; gSeries() && j < L.na && j < 4; ++j) {
        int angle = L.ang[j];
        if (angle < -180 || angle > 180) continue;
        u8 code = (u8)laneArrow(angle);
        bool duplicate = code == m.lanes.arrow[i];
        for (u32 q = 0; q < m.lanes.extraCount[i]; ++q)
          if (m.lanes.extra[i][q] == code) duplicate = true;
        if (!duplicate && m.lanes.extraCount[i] < 4)
          m.lanes.extra[i][m.lanes.extraCount[i]++] = code;
      }
    }
    if (gSeries())
      fitLanes(m.lanes);
  }
}

// The lane row on the same maneuver (1.3.1). iOS's lane data drops out for a moment (the lane index moves on before its lane set
// arrives, LaneGuidanceShowing off between two lane events) and a row that went was sent again when it came back, each change at
// most every 3 s: on the cluster the row went off and on. A row that goes now stays kLaneGapMs, and a new row is sent once it has
// been the same on two ticks in a row (500 ms apart).
// 1.6.1 (bugfinderx issue #3, G-series HUD, TMAP: "the lane markings keep moving up and down whenever the car is moving"; a video:
// at 1.6-1.8 km from a left turn the row went off for 0.5-3 s and grew back in, again and again, and stayed while the car stood).
// Far from the turn TMAP's lanes are those of the junctions on the way, which change as the car drives, and each new row is sent
// again, which the KOMBI shows by taking the row away and drawing it in. Now:
//   * the row only within g_lanesWithin metres of the turn (800; switch kombi_lanes_within, 0 = at any distance as before), and
//     once shown until kLanesSlackM further (GPS jumps): no row from the iPhone's lanes further away;
//   * a new row on the same maneuver only after kCandTicks ticks the same (1.5 s; was 2) and kLaneChangeMs after the last graph
//     (5 s; was 3).
// rghook.c's hold (LANE_HOLD_BACK) gives way to a GPS jump of up to 250 m (was 50).
const u32 kLaneGapMs = 2500;
const u32 kLanesSlackM = 200, kCandTicks = 3, kLaneChangeMs = 5000;
const u32 kLaneAwayM = 250;  // G series: the row held for a maneuver goes once the car is this much further from it than it was
// 1.6.3 (J29 / A90 Supra, Google Maps and Apple Maps: "the turn-by-turn shows wrong directional arrows and constant flickering"):
// every new arrow or street is a maneuver block on the KOMBI (a whole graph when in-place updates are refused), which redraws the
// arrow. A maneuver whose arrow or street went back and forth (an update of it without its type, rghook.c, read as straight on;
// a street with two spellings) was drawn again on each change, 4 s apart for a street. Now another arrow or street on the maneuver
// already shown (the same index) is drawn once it has been the same on kManTicks ticks in a row (1 s); a new maneuver at once.
const u32 kManTicks = 2;
// G series: separate lane and maneuver confirmation counts; see candTicksNeed() and manTicksNeed().
inline u32 candTicksNeed() {
  return gSeries() ? rg_g30_value(CC_LANE) : kCandTicks;
}
inline u32 manTicksNeed() {
  return gSeries() ? rg_g30_value(CC_MAN) : kManTicks;
}
// G series: separate lane position feed interval (feedEveryMs); other cars once a second.
inline u32 feedEveryMs() {
  return gSeries() ? rg_g30_value(CC_FEED) : 1000;
}
inline u32 &lanesWithin() {  // g_lanesWithin (rgkombi.cpp: kombi_lanes_within), header-only
  static u32 v = 800;
  return v;
}

// ---- CPA Refine 1.1.0 / 1.1.1: the song title on the KOMBI's street line ----------------------------------------------------------
// The KOMBI has one text the guidance can set (the street, TextResource 0x03), shown in the cluster and the HUD. 1.1.1 (the owner,
// 2026-12-16): a new song is shown once on a route, in place of the street (1.1.4: no longer without a route):
// "title - artist" (Hangul without its spaces, Latin text keeps them); when it fits the field it stays kSongFitMs and goes; when it is
// wider, its start stays kSongHoldMs, then it moves one character every kSongStepMs until its end is in the field, which stays
// kSongEndMs, and it goes. On a route: not within kSongNearM of the turn (a song that comes there is not shown, one shown stops there
// and is not shown again).
const u32 kAwayGraceMs = 3000;  // CPA Refine 1.1.1: LaneFix's grace after a new maneuver (tickG)
const u32 kSongNearM = 150, kSongFitMs = 5000, kSongHoldMs = 3000, kSongStepMs = 700, kSongEndMs = 1500;
struct Song {
  char text[192];  // "title - artist" as shown
  u32 steps;       // characters it moves (0: it fits)
  u32 start;       // 0: nothing shown
  char shown[96];  // the window last returned (songNow)
};
Song g_song;
inline bool isHangulAt(const char *s, u32 i, u32 n) {  // a non-ASCII character starts at or ends just before byte i
  return (i < n && (u8)s[i] >= 0x80) || (i > 0 && (u8)s[i - 1] >= 0x80);
}
// spaces next to Hangul (any non-ASCII letter) out; runs of spaces made one; ends trimmed
inline void songSqueeze(const char *in, char *out, u32 cap) {
  u32 n = zlen(in), k = 0;
  for (u32 i = 0; i < n && k + 1 < cap; i++) {
    char c = in[i] == '\t' || in[i] == '\n' || in[i] == '\r' ? ' ' : in[i];
    if (c == ' ') {
      if (!k || out[k - 1] == ' ')
        continue;
      u32 j = i;
      while (j < n && (in[j] == ' ' || in[j] == '\t'))
        j++;
      if ((u8)out[k - 1] >= 0x80 || (j < n && (u8)in[j] >= 0x80))
        continue;
    }
    out[k++] = c;
  }
  while (k && out[k - 1] == ' ')
    k--;
  out[k] = 0;
}
// "(...)" and "[...]" out of a title (as CPA_own v1.9), unless nothing would be left
inline void songNoBrackets(const char *in, char *out, u32 cap) {
  u32 k = 0;
  int depth = 0;
  for (const char *q = in; *q && k + 1 < cap; q++) {
    if (*q == '(' || *q == '[')
      depth++;
    else if ((*q == ')' || *q == ']') && depth)
      depth--;
    else if (!depth)
      out[k++] = *q;
  }
  out[k] = 0;
  bool any = false;
  for (u32 i = 0; i < k; i++)
    any = any || out[i] != ' ';
  if (!any)
    copyText(out, cap, in);
}
// the text as it is when it fits width, else cut before the first character that no longer fits with "…" after it
inline void songFit(const char *in, char *out, u32 cap, u32 width) {
  u32 n = zlen(in);
  if (textW(in, n) <= width) {
    copyText(out, cap, in);
    return;
  }
  const u32 ell = 1000;  // "…" (U+2026), 3 bytes: as wide as a CJK character
  u32 k = 0, w = 0;
  while (k < n) {
    u32 c = 1;
    while (k + c < n && ((u8)in[k + c] & 0xc0) == 0x80)
      c++;
    u32 cw = textW(in + k, c);
    if (w + cw + ell > width || k + c + 4 > cap)
      break;
    w += cw;
    k += c;
  }
  while (k && in[k - 1] == ' ')
    k--;
  for (u32 i = 0; i < k; i++)
    out[i] = in[i];
  out[k++] = (char)0xe2;
  out[k++] = (char)0x80;
  out[k++] = (char)0xa6;
  out[k] = 0;
}
// title and artist as shown: brackets out of the title, Hangul spaces out
inline void songClean(const char *title, const char *artist, char *t, char *a, u32 cap) {
  char b[192];
  songNoBrackets(title, b, sizeof b);
  songSqueeze(b, t, cap);
  songSqueeze(artist, a, cap);
}
inline void songJoin(const char *t, const char *a, char *o, u32 cap) {
  u32 k = 0;
  for (const char *q = t; *q && k + 1 < cap; q++)
    o[k++] = *q;
  if (a[0] && k + 4 < cap) {
    o[k++] = ' ';
    o[k++] = '-';
    o[k++] = ' ';
    for (const char *q = a; *q && k + 1 < cap; q++)
      o[k++] = *q;
  }
  o[k] = 0;
}
// the number of characters in s (UTF-8)
inline u32 songChars(const char *s) {
  u32 c = 0;
  for (; *s; s++)
    c += ((u8)*s & 0xc0) != 0x80;
  return c;
}
// the part of s from its at'th character on that fits width
inline void songWindow(const char *s, u32 at, u32 width, char *o, u32 cap) {
  u32 n = zlen(s), i = 0;
  for (u32 c = 0; c < at && i < n; c++) {
    i++;
    while (i < n && ((u8)s[i] & 0xc0) == 0x80)
      i++;
  }
  u32 k = 0, w = 0;
  while (i < n && k + 4 < cap) {
    u32 c = 1;
    while (i + c < n && ((u8)s[i + c] & 0xc0) == 0x80)
      c++;
    u32 cw = textW(s + i, c);
    if (w + cw > width)
      break;
    for (u32 j = 0; j < c; j++)
      o[k++] = s[i + j];
    w += cw;
    i += c;
  }
  o[k] = 0;
}
// the characters s has to move until its end is in width (0: it fits)
inline u32 songStepsFor(const char *s, u32 width) {
  u32 n = zlen(s), chars = songChars(s);
  if (textW(s, n) <= width)
    return 0;
  for (u32 at = 1; at < chars; at++) {  // the first start whose rest fits
    u32 i = 0;
    for (u32 c = 0; c < at && i < n; c++) {
      i++;
      while (i < n && ((u8)s[i] & 0xc0) == 0x80)
        i++;
    }
    if (textW(s + i, n - i) <= width)
      return at;
  }
  return chars ? chars - 1 : 0;
}
// a new song: shown from now on (start 0 when there is no title)
inline void songSet(const char *title, const char *artist, u32 now) {
  char t[96], a[96];
  songClean(title, artist, t, a, sizeof t);
  g_song.shown[0] = 0;
  if (!t[0]) {
    g_song.start = 0;
    g_song.text[0] = 0;
    return;
  }
  songJoin(t, a, g_song.text, sizeof g_song.text);
  g_song.steps = songStepsFor(g_song.text, roadWidth());
  g_song.start = now ? now : 1;
}
// how long the song is shown, all told
inline u32 songTotalMs() {
  return g_song.steps ? kSongHoldMs + (g_song.steps - 1) * kSongStepMs + kSongEndMs : kSongFitMs;
}
// the text shown now, 0 when the song's time is over (or none)
inline const char *songNow(u32 now) {
  if (!g_song.start)
    return 0;
  u32 e = now - g_song.start;
  if (e >= songTotalMs()) {
    g_song.start = 0;
    return 0;
  }
  u32 at = 0;
  if (g_song.steps && e >= kSongHoldMs) {
    at = songDiv(e - kSongHoldMs, kSongStepMs, 0) + 1;
    if (at > g_song.steps)
      at = g_song.steps;
  }
  songWindow(g_song.text, at, roadWidth(), g_song.shown, sizeof g_song.shown);
  return g_song.shown;
}
struct Output {
  Graph g;
  Client c;
  Batch b, all;
  bool shown, inplaceOk, failed, clearFailed;
  u32 rejects;  // v1.9.09: rejections in a row (route graph or distance), see rejected()
  bool frNeedsClear, frWaiting, frSpent, frRetrying;  // FR-01 (G series, 오사방's G30 port, v2.0)
  u32 frLastSeq, frRetryAt;
  int lastDir, lastUnit;
  char lastRoad[96], lastDist[16];
  char lastSong[96];  // CPA Refine 1.1.0: the song text shown in the street line ("" = the street)
  Lanes lastLanes;
  u32 tGraph, tPos, retryAt;
  Lanes candLanes;  // a new lane row seen once
  bool candValid, lanesGone, lanesNear, laneBlocked;
  u32 tLanesGone, candTicks, laneLeast, lastEpoch;
  u32 tManChange;  // CPA Refine 1.1.1: when another maneuver (or route) came, for kAwayGraceMs
  u32 lastIndex;  // the maneuver shown (1.6.3)
  bool candManValid;  // another arrow / street for it, seen candManTicks ticks in a row
  int candDir;
  char candRoad[96];
  u32 candManTicks;
  // LP-08: independent proof streak; no changes to existing seven-tick debounce.
  bool lpEverLane;
  u32 lpTicks, lpGen, lpId;
  Lanes lpLanes;
  // CPA Refine 1.4.8_Test: the last lane row the KOMBI refused though it took the same maneuver without it, and how many such rows
  // this session: that row is not sent again, after kLaneRefusals no row at all
  Lanes refusedRow;
  u32 laneRefusals;
  enum {
    kLaneRefusals = 3
  };
  void dropRefused(Lanes &l) const {
    if (l.n && (laneRefusals >= kLaneRefusals || (laneRefusals && sameLanes(l, refusedRow))))
      l.n = 0;
  }
  void lpResetProof() { lpTicks = lpGen = lpId = 0; lpLanes.n = 0; }
  void lpObserve(const Man &m, bool eligible) {
    if (!eligible || !m.lpGeneration || !m.lanes.n) { lpResetProof(); return; }
    if (lpGen != m.lpGeneration || lpId != m.lpLaneId || !sameLanes(lpLanes, m.lanes)) {
      lpGen = m.lpGeneration; lpId = m.lpLaneId; lpLanes = m.lanes; lpTicks = 1;
    } else if (lpTicks < candTicksNeed()) ++lpTicks;
  }

  // G series (the G30 owner's, from his captures): the batch's current position (Type 17, offset 22) and the guidance state's
  // (Type 33, 59 bytes, state 2, offset 47) set to the position the feed sends, so the KOMBI gets one position, not two
  void syncCurrent(Batch &x, bool newGraph, const Man &m) {
    u32 pos;
    if (!gSeries())
      return;
    if (!m.lanes.n || !g.feedPosition(m.hasStep, m.metres, pos) || !pos) return;
    bool ready = !newGraph;
    for (u32 i = 0; i < x.n; ++i) {
      u8 *p = x.data + x.off[i];
      u32 n = x.len[i];
      if (x.method[i] != 9 || n < 30 || getU32(p) != g.handle) continue;
      if (newGraph && modelType(p,n) == 17 && f64ToU(p+22)) {
        uToF64(p+22,pos);
        ready = true;
      } else if (ready && modelType(p,n) == 33 && n == 59 && p[30] == 2) {
        uToF64(p+47,pos);
      }
    }
  }
  void init() {
    g.init();
    c.init();
    reset();
    failed = clearFailed = false;
    frNeedsClear = frWaiting = frSpent = frRetrying = false;
    frLastSeq = frRetryAt = 0;
    retryAt = 0;
    rejects = 0;
    refusedRow.n = laneRefusals = 0;
  }
  // CPA Refine 1.4.8_Test: refused three times in a row, the next try is kRejectWaitMs away (the widget may show the song meanwhile:
  // rgkombi.cpp); a new route tries at once
  enum {
    kRejectWaitMs = 120000
  };
  bool resting(u32 now) const {
    return rejects >= 3 && retryAt && (int)(now - retryAt) < 0;
  }
  void newRoute() {
    if (rejects >= 3)
      rejects = retryAt = 0;
  }
  void reset() {
    shown = false;
    inplaceOk = true;
    lastDir = lastUnit = -1;
    lastRoad[0] = lastDist[0] = 0;
    lastSong[0] = 0;
    lastLanes.n = 0;
    tGraph = tPos = 0;
    candValid = lanesGone = lanesNear = laneBlocked = false;
    candLanes.n = 0;
    tLanesGone = candTicks = laneLeast = lastEpoch = tManChange = 0;
    lastIndex = 0;
    candManValid = false;
    candDir = -1;
    candRoad[0] = 0;
    candManTicks = 0;
    lpEverLane = false; lpResetProof();
  }
  void log(const char *fmt, const char *a = "", const char *b2 = "") {
    if (!g_log)
      return;
    char m[200];
    u32 k = 0;
    for (const char *p = fmt; *p && k + 1 < sizeof m; p++) {
      if (p[0] == '%' && p[1] == 's') {
        const char *s = a;
        a = b2;
        b2 = "";
        while (*s && k + 1 < sizeof m)
          m[k++] = *s++;
        p++;
      } else
        m[k++] = *p;
    }
    m[k] = 0;
    g_log(m);
  }
  static bool eq(const char *x, const char *y) {
    while (*x && *x == *y) {
      x++;
      y++;
    }
    return *x == *y;
  }
  static void cpy(char *d, const char *s, u32 cap) {
    u32 i = 0;
    while (s[i] && i + 1 < cap) {
      d[i] = s[i];
      i++;
    }
    d[i] = 0;
  }

  int send(const char *what, const Batch &x) {
    Client::Result r = c.send(x, frRetrying);
    if (r != Client::kOk)
      log("CarPlayMenu: KOMBI: %s FAILED: %s", what, c.detail);
    return r;
  }
  // v1.9.09 (cafe report, G32 2019, HMI 2403, Kakao Map, 2026-12-12 20:10 KST: "the arrow froze until a reboot"): the KOMBI took the
  // first parts of a route graph and then rejected it ("route graph FAILED: reply is not a matching E_OK"); up to v1.9.08 the
  // output then stopped for the session without a clear, so the arrow it had already drawn stayed. Why the KOMBI rejected it is not
  // known (the same car took the drive before it). Now a rejected route graph or distance update clears the KOMBI at once (also when
  // nothing is taken as shown), and the whole graph goes again 10 s later; after 3 rejections in a row it stays cleared and off
  // for the session (a graph taken in between starts the count again). Not tried in a car.
  // CPA Refine 1.4.8_Test (the car, 2026-12-26: three refusals of one lane row, and no arrow, song or RPM screen until the next CarPlay
  // session): never off for good; after 3 in a row the next try comes kRejectWaitMs later or with a new route.
  void rejected(const char *what, u32 now) {
    bool ok = c.cancel(g);
    clearFailed = !ok;
    reset();
    rejects++;
    if (rejects >= 3) {
      rejects = 3;
      log(ok ? "CarPlayMenu: KOMBI rejected the %s (3 of 3): cleared; again in 2 minutes or with a new route"
             : "CarPlayMenu: KOMBI rejected the %s (3 of 3): the clear FAILED too; again in 2 minutes or with a new route", what);
      retryAt = now + kRejectWaitMs;
      if (!retryAt)
        retryAt = 1;
      return;
    }
    const char n[2] = { (char)('0' + rejects), 0 };  // log() takes strings only
    log(ok ? "CarPlayMenu: KOMBI rejected the %s (%s of 3): cleared; the whole graph again in 10 s"
           : "CarPlayMenu: KOMBI rejected the %s (%s of 3): the clear FAILED; the whole graph again in 10 s", what, n);
    retryAt = now + 10000;
  }
  // a link problem: the next tick tries again after 5 s, with the whole graph
  void linkLost(u32 now) {
    reset();
    c.closeFd();
    retryAt = now + 5000;
  }

  // a row with a lane of more than one arrow as it would go out now (G series, before a refusal)
  static bool composite(const Lanes *l) {
    if (!l || !rg_g30_value(CC_FALLBACK))
      return false;
    for (u32 i = 0; i < l->n; i++) {
      u8 c[5];
      if (laneCodes(*l, i, c) > 1)
        return true;
    }
    return false;
  }
  bool frIntercept(int r) {
    if (!gSeries() || r == Client::kOk || (!frRetrying && (r != Client::kRejected || !c.frType40Reject))) return false;
    if (frRetrying) log("FR-01: recovery graph failed; cleanup only");
    frRetrying = false;
    frNeedsClear = true;
    log("FR-01: Type40 idx3 0x26; stop batch, defer cleanup to ownership check");
    return true;
  }
  // CPA Refine 1.4.8_Test: the KOMBI refused the maneuver with its lane row: the same maneuver without the row. Taken: the row was the
  // reason (dropRefused), and one arrow a lane, tried on the way, was not the cure
  bool withoutLanes(const Man &m, u32 now) {
    static Man n;
    n = m;
    n.lanes.n = 0;
    if (!showManeuver(n, now))
      return false;
    compositeOff() = false;
    refusedRow = m.lanes;
    laneRefusals++;
    char c[2] = { (char)('0' + m.lanes.n % 10), 0 };
    log(laneRefusals >= kLaneRefusals ? "CarPlayMenu: KOMBI refused a row of %s lanes: the arrow without it; no lanes any more this session"
                                      : "CarPlayMenu: KOMBI refused a row of %s lanes: the arrow without it", c);
    return true;
  }
  bool showManeuver(const Man &m, u32 now) {
    if (g_d1_context) g_d1_context("MANEUVER", m.index, m.metres, m.lanes.n, 0, g.m0, g.span);
    const Lanes *lp = m.lanes.n ? &m.lanes : 0;
    bool done = false;
    if (shown && inplaceOk && g.maneuver(m.dir, m.road, m.dist, m.unit, lp, all, b)) {
      syncCurrent(b, false, m);
      int r = send("in-place maneuver", b);
      if (frIntercept(r)) return false;
      if (r == Client::kOk)
        done = true;
      else if (r == Client::kRejected && composite(lp)) {  // G series: perhaps the lanes with more than one arrow (fallback below)
        compositeOff() = true;
        log("CarPlayMenu: KOMBI: in-place update with composite lanes rejected: one arrow a lane from now on (G series)");
        if (g.maneuver(m.dir, m.road, m.dist, m.unit, lp, all, b)) {
          syncCurrent(b, false, m);
          r = send("in-place maneuver", b);
          if (frIntercept(r)) return false;
          if (r == Client::kOk)
            done = true;
        }
        if (!done && r == Client::kRejected) {
          if (lp)
            return withoutLanes(m, now);
          log("CarPlayMenu: KOMBI: in-place update rejected: whole graphs from now on");
          inplaceOk = false;
        } else if (!done) {
          linkLost(now);
          return false;
        }
      } else if (r == Client::kRejected) {
        if (lp)
          return withoutLanes(m, now);
        log("CarPlayMenu: KOMBI: in-place update rejected: whole graphs from now on");
        inplaceOk = false;
      } else {
        linkLost(now);
        return false;
      }
    }
    if (!done) {
      if (!g.start(m.dir, m.road, m.dist, m.unit, lp, b)) {
        log("CarPlayMenu: KOMBI: internal error: unexpected template layout");
        failed = true;
        return false;
      }
      syncCurrent(b, true, m);
      int r = send("route graph", b);
      if (frIntercept(r)) return false;
      if (r == Client::kRejected && composite(lp)) {  // G series: once, the same graph with one arrow a lane
        compositeOff() = true;
        log("CarPlayMenu: KOMBI: route graph with composite lanes rejected: one arrow a lane from now on (G series)");
        if (!g.start(m.dir, m.road, m.dist, m.unit, lp, b)) {
          failed = true;
          return false;
        }
        syncCurrent(b, true, m);
        r = send("route graph", b);
        if (frIntercept(r)) return false;
      }
      if (r == Client::kRejected && lp)
        return withoutLanes(m, now);
      if (r == Client::kRejected) {
        rejected("route graph", now);
        return false;
      }
      if (r != Client::kOk) {
        linkLost(now);
        return false;
      }
      frRetrying = false;
      // 1.6.3 (J29 / A90 Supra, USA: "randomly changes to the European speed limit sign on the cluster and the HUD, then back to
      // the US one"): a whole graph is a route start for the KOMBI (guidance state 1, then 2) and the clear its end (7, 5, 0), as
      // the BMW navigation's own. None of the fields sent names a country or a sign style that is known, and the template is a US
      // car's (miles and feet); but whether the KOMBI's sign follows the guidance state is not known either. So both are logged
      // without the debug log, with the time of day (rgkombi.cpp), to be lined up with the sign changes. Every in-place update ends
      // in guidance state 2 as well: since 1.6.3 there are fewer (no redraw for a maneuver without its data, or for an arrow or
      // street going back and forth).
      log("CarPlayMenu: KOMBI: route start (the whole graph)");
      rejects = 0;
    }
    if (!shown || lastIndex != m.index || lastEpoch != m.laneEpoch) {
      lpEverLane = false; lpResetProof();
    }
    if (m.lanes.n) lpEverLane = true;
    shown = true;
    tGraph = now;
    lastDir = m.dir;
    lastIndex = m.index;
    lastEpoch = m.laneEpoch;
    candManValid = false;
    lastUnit = m.unit;
    cpy(lastRoad, m.road, sizeof lastRoad);
    cpy(lastDist, m.dist, sizeof lastDist);
    if (gSeries() && g_debug && g_debug() && !sameLanes(m.lanes, lastLanes))
      log(m.lanes.n ? "LaneFix: lane row installed/replaced" : "LaneFix: lane row cleared");
    lastLanes = m.lanes;
    if (m.lanes.n && (!laneLeast || (m.metres && m.metres < laneLeast))) laneLeast = m.metres;
    if (m.lanes.n)
      feed(m, now, true);
    return true;
  }
  // the lane row's position feed: once a second while a row is shown, so the KOMBI keeps the row on. 1.5.7 (ghackt issue #49,
  // G30: the row went about a second after it came, 190 m before the turn): also when the position has not moved. Until 1.5.6 (as
  // NBT-AAD) only a moved one went; the position stays at the section's span (180 m) while the turn is further away, and stays
  // while the car stands, so there nothing followed the update that drew the row. If the G30's KOMBI drops a row whose position
  // has gone stale (not proven: no log of it yet), this keeps it; a KOMBI that does not gets the same position again.
  void feed(const Man &m, u32 now, bool force) {
    if (!force && now - tPos < feedEveryMs())
      return;
    u32 pos;
    if (!g.feedPosition(m.hasStep, m.metres, pos))
      return;
    if (!g.position(pos, b))
      return;
    if (g_d1_context) g_d1_context("POSITION", m.index, m.metres, lastLanes.n, pos, g.m0, g.span);
    if (send("position", b) != Client::kOk) {
      linkLost(now);
      return;
    }
    tPos = now;
  }
  void clear() {
    if (shown) {
      bool ok = c.cancel(g);
      clearFailed = !ok;
      log(ok ? "CarPlayMenu: KOMBI: cleared" : "CarPlayMenu: KOMBI: clear FAILED: %s", c.detail);
    }
    reset();
  }

  // one tick of the worker: have = the iPhone guides (m filled), else whatever is shown is cleared
  void tick(bool have, const Man &m, u32 now) {
    if (gSeries()) {
      tickG(have, m, now);
      return;
    }
    if (failed)
      return;
    if (!have) {
      if (shown)
        clear();
      return;
    }
    if (retryAt && (int)(now - retryAt) < 0)
      return;
    retryAt = 0;
    // A new street alone redraws the whole graph (the cluster blinks): only the maneuver's own street does, and not within 4 s of
    // the last graph; the car's current road (the maneuver names none) changes as it drives and redraws nothing. 1.6.3: on the
    // maneuver already shown, another arrow or street only once it has stayed kManTicks ticks (steadyMan); a new maneuver at once.
    bool roadSame = eq(m.road, lastRoad) || m.roadFb, sameIdx = shown && m.index == lastIndex;
    bool same = shown && m.dir == lastDir && (roadSame || now - tGraph < 4000);
    if (!same && sameIdx && !steadyMan(m))
      same = true;
    else if (same || !sameIdx)
      candManValid = false;
    static Man mm;  // m with the lane row as it is to be shown (kLaneGapMs, kCandTicks ticks)
    mm = m;
    dropRefused(mm.lanes);
    if (same && shown) {  // what is shown stays (a change not yet steady, or a street within 4 s of the last graph)
      mm.dir = lastDir;
      if (!roadSame)
        cpy(mm.road, lastRoad, sizeof mm.road);
    }
    if (!same)
      lanesNear = false;
    if (lanesWithin() && m.metres) {  // 1.6.1: near the turn only (unknown metres: as before)
      lanesNear = m.metres <= lanesWithin() + (lanesNear ? kLanesSlackM : 0);
      if (!lanesNear)
        mm.lanes.n = 0;
    }
    if (same)
      steadyLanes(mm, now);
    else
      candValid = lanesGone = false;
    if (!same || (!sameLanes(mm.lanes, lastLanes) && now - tGraph >= kLaneChangeMs)) {
      if (showManeuver(mm, now) && g_debug && g_debug()) {
        char d[48];  // "02, 190 (2 lanes)": the lane row as sent (1.5.7)
        u32 k = 0;
        d[k++] = '0' + (char)(m.dir / 10 % 10);
        d[k++] = '0' + (char)(m.dir % 10);
        d[k++] = ',';
        d[k++] = ' ';
        for (const char *q = m.dist; *q && k < 30; q++)
          d[k++] = *q;
        for (const char *q = " ("; *q; q++)
          d[k++] = *q;
        d[k++] = (char)('0' + lastLanes.n % 10);
        for (const char *q = " lanes)"; *q; q++)
          d[k++] = *q;
        d[k] = 0;
        log("CarPlayMenu: KOMBI: maneuver direction %s", d);
      }
      return;
    }
    if (!eq(m.dist, lastDist) || m.unit != lastUnit) {
      if (!g.distance(m.dist, m.unit, b)) {
        log("CarPlayMenu: KOMBI: internal error: distance template");
        failed = true;
        return;
      }
      int r = send("distance", b);
      if (r == Client::kRejected) {
        rejected("distance update", now);
        return;
      }
      if (r != Client::kOk) {
        linkLost(now);
        return;
      }
      cpy(lastDist, m.dist, sizeof lastDist);
      lastUnit = m.unit;
    }
    if (lastLanes.n)
      feed(m, now, false);
  }
  // G series (the G30 owner's LaneFix): a maneuver is the same only with its index and the route's (lane epoch); its lane row is
  // held until another maneuver, a new route or kLaneAwayM further away (steadyLanesG)
  void tickG(bool have, const Man &m, u32 now) {
    if (frNeedsClear || frWaiting) return; // worker owns recovery
    if (failed)
      return;
    if (!have) {
      if (shown)
        clear();
      return;
    }
    if (retryAt && (int)(now - retryAt) < 0)
      return;
    retryAt = 0;
    // A new street alone redraws the whole graph (the cluster blinks): only the maneuver's own street does, and not within 4 s of
    // the last graph; the car's current road (the maneuver names none) changes as it drives and redraws nothing. 1.6.3: on the
    // maneuver already shown, another arrow or street only once it has stayed kManTicks ticks (steadyMan); a new maneuver at once.
    bool roadSame = eq(m.road, lastRoad) || m.roadFb;
    bool sameIdx = shown && m.index == lastIndex && m.laneEpoch == lastEpoch;
    bool same = sameIdx && m.dir == lastDir && (roadSame || now - tGraph < 4000);
    if (!same && sameIdx && !steadyMan(m))
      same = true;
    else if (same || !sameIdx)
      candManValid = false;
    static Man mm;
    mm = m;
    dropRefused(mm.lanes);
    if (same && shown) {
      mm.dir = lastDir;
      if (!roadSame) cpy(mm.road, lastRoad, sizeof mm.road);
    }
    // CPA Refine 1.1.0: the song in the street line (songSet); its start, each part and its end go out at once (past the 4 s and the
    // steady-street waits); lastRoad keeps the street, so the street's own rules are unchanged
    const char *song = 0;
    if (g_song.start) {
      if (m.metres && m.metres <= kSongNearM) {  // near the turn: the street (a song there is not shown, one shown stops for good)
        if (g_debug && g_debug())
          log(lastSong[0] ? "CPA Refine: song stopped near the turn (%s m)" : "CPA Refine: song not shown: near the turn (%s m)", m.dist);
        g_song.start = 0;
      } else
        song = songNow(now);
    }
    char realRoad[96];
    cpy(realRoad, mm.road, sizeof realRoad);
    if (song)
      cpy(mm.road, song, sizeof mm.road);
    const bool songEdge = shown && sameIdx && !eq(song ? song : "", lastSong);
    bool invalidate = false;
    if (!sameIdx) {
      if (shown && lastLanes.n && g_debug && g_debug()) log("LaneFix: maneuver or route changed");
      lanesNear = candValid = lanesGone = laneBlocked = false;
      laneLeast = 0;
      tManChange = now ? now : 1;
    } else if (lastLanes.n && !laneBlocked && m.metres) {
      // CPA Refine 1.1.1 (Naver Map, 2026-12-16 19:51-20:03 KST: lanes on for a second, then gone): Naver sends the next maneuver
      // and its lanes at the turn with the old distance (7 m), its own distance (312 m) a second later. A distance that grows within
      // kAwayGraceMs of the new maneuver is its first distance, not the car moving away: the least distance starts again from it.
      if (tManChange && now - tManChange < kAwayGraceMs && laneLeast && m.metres > laneLeast) {
        if (g_debug && g_debug()) log("LaneFix: the new maneuver's own distance (%s m): lanes kept", m.dist);
        laneLeast = m.metres;
      } else if (laneLeast && m.metres > laneLeast && m.metres - laneLeast > rg_g30_value(CC_AWAY)) {
        laneBlocked = invalidate = true;
        candValid = false;
        if (g_debug && g_debug()) log("LaneFix: moving away; old lanes invalidated");
      } else if (!laneLeast || m.metres < laneLeast) laneLeast = m.metres;
    }
    // Existing distance limit gates initial display and new lane candidates, not the held row.
    if (lanesWithin() && m.metres) {
      lanesNear = m.metres <= lanesWithin() + (lanesNear ? kLanesSlackM : 0);
      if (!lanesNear) mm.lanes.n = 0;
    }
    // Observe the raw candidate before steadyLanesG can replace it with the displayed row.
    lpObserve(mm, same && sameIdx && m.dir == lastDir && roadSame && !laneBlocked && !invalidate && !lpEverLane && !lastLanes.n);
    if (laneBlocked) mm.lanes.n = 0;
    else if (sameIdx)
      steadyLanesG(mm, now);
    const bool lpFirst = same && sameIdx && m.dir == lastDir && roadSame && !invalidate && !laneBlocked && !lpEverLane &&
        !lastLanes.n && mm.lanes.n && lpTicks >= candTicksNeed() && lpGen &&
        sameLanes(mm.lanes, lpLanes);
    if (!same || invalidate || songEdge ||
        (!sameLanes(mm.lanes, lastLanes) && (lpFirst || now - tGraph >= rg_g30_value(CC_GRAPH)))) {
      if (lpFirst && now - tGraph < rg_g30_value(CC_GRAPH) && g_debug && g_debug())
        log("LP-08: first lane proof; graph interval exception");
      bool sent = showManeuver(mm, now);
      if (sent) {
        cpy(lastRoad, realRoad, sizeof lastRoad);
        cpy(lastSong, song ? song : "", sizeof lastSong);
        if (songEdge && g_debug && g_debug())
          log(song ? "CPA Refine: song in the street line: %s" : "CPA Refine: street line back%s", song ? song : "");
      }
      if (sent && g_debug && g_debug()) {
        char d[48];  // "02, 190 (2 lanes)": the lane row as sent (1.5.7)
        u32 k = 0;
        d[k++] = '0' + (char)(m.dir / 10 % 10);
        d[k++] = '0' + (char)(m.dir % 10);
        d[k++] = ',';
        d[k++] = ' ';
        for (const char *q = m.dist; *q && k < 30; q++)
          d[k++] = *q;
        for (const char *q = " ("; *q; q++)
          d[k++] = *q;
        d[k++] = (char)('0' + lastLanes.n % 10);
        for (const char *q = " lanes)"; *q; q++)
          d[k++] = *q;
        d[k] = 0;
        log("CarPlayMenu: KOMBI: maneuver direction %s", d);
      }
      return;
    }
    if (!eq(m.dist, lastDist) || m.unit != lastUnit) {
      if (!g.distance(m.dist, m.unit, b)) {
        log("CarPlayMenu: KOMBI: internal error: distance template");
        failed = true;
        return;
      }
      if (g_d1_context) g_d1_context("DISTANCE", m.index, m.metres, lastLanes.n, 0, g.m0, g.span);
      int r = send("distance", b);
      if (r == Client::kRejected) {
        rejected("distance update", now);
        return;
      }
      if (r != Client::kOk) {
        linkLost(now);
        return;
      }
      cpy(lastDist, m.dist, sizeof lastDist);
      lastUnit = m.unit;
    }
    if (lastLanes.n)
      feed(m, now, false);
  }
  // another arrow or street for the maneuver shown: true once it has been the same kManTicks ticks in a row (1.6.3)
  bool steadyMan(const Man &m) {
    if (candManValid && candDir == m.dir && eq(candRoad, m.road))
      return ++candManTicks >= manTicksNeed();
    candManValid = true;
    candDir = m.dir;
    cpy(candRoad, m.road, sizeof candRoad);
    candManTicks = 1;
    return manTicksNeed() <= 1;
  }
  // the lane row to show for the maneuver already shown: the last one through a gap shorter than kLaneGapMs, a new one only when
  // seen on kCandTicks ticks in a row (until then the last one)
  void steadyLanes(Man &m, u32 now) {
    if (!m.lanes.n) {
      candValid = false;
      if (!lastLanes.n)
        return;
      if (!lanesGone) {
        lanesGone = true;
        tLanesGone = now;
      }
      if (now - tLanesGone < kLaneGapMs)
        m.lanes = lastLanes;
      return;
    }
    lanesGone = false;
    if (sameLanes(m.lanes, lastLanes)) {
      candValid = false;
      return;
    }
    if (candValid && sameLanes(m.lanes, candLanes)) {
      if (++candTicks >= kCandTicks)
        return;  // seen kCandTicks times in a row: the new row goes out (at most every kLaneChangeMs, tick)
      m.lanes = lastLanes;
      return;
    }
    candLanes = m.lanes;
    candValid = true;
    candTicks = 1;
    m.lanes = lastLanes;
  }
  // G series (LaneFix): a missing lane row is not a deletion. Keep the last displayed row for this
  // maneuver until an actual boundary, route end or driving-away guard. Debounce valid replacements.
  void steadyLanesG(Man &m, u32 now) {
    (void)now;
    if (!m.lanes.n) {
      candValid = false;
      if (!lastLanes.n) return;
      if (!lanesGone && g_debug && g_debug()) log("LaneFix: missing lane data; keeping displayed row");
      lanesGone = true;
      m.lanes = lastLanes;
      return;
    }
    lanesGone = false;
    if (sameLanes(m.lanes, lastLanes)) {
      candValid = false;
      return;
    }
    if (candValid && sameLanes(m.lanes, candLanes)) {
      if (++candTicks >= candTicksNeed())
        return;  // seen candTicksNeed() times in a row: the new row goes out (at most every kLaneChangeMs, tick)
      m.lanes = lastLanes;
      return;
    }
    candLanes = m.lanes;
    candValid = true;
    candTicks = 1;
    m.lanes = lastLanes;
  }
};

// "a.b.c.d:port" -> an address (tests: RGHOOK_KOMBI, CPM_KOMBI_ADDR); false = keep the KOMBI's
inline bool parseAddr(const char *s, u8 *ip, u16 &port) {
  u32 v[5] = { 0, 0, 0, 0, 0 }, k = 0;
  for (; *s && k < 5; s++) {
    if (*s >= '0' && *s <= '9')
      v[k] = v[k] * 10 + (u32)(*s - '0');
    else if (*s == '.' || *s == ':')
      k++;
    else
      return false;
  }
  if (k != 4)
    return false;
  for (int i = 0; i < 4; i++)
    ip[i] = (u8)v[i];
  port = (u16)v[4];
  return true;
}

}  // namespace kombi
