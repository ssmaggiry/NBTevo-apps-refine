// CPA Refine 1.4.0_Test: the RPM screen of the safe-drive HUD widget (277 x 160 BGRA), the owner's design of 2026-12-21:
// the shift light (10 lights lit one by one from shift[0]: 4 green, 3 yellow, 3 red; all red blinking from shift[1]), the factory sport HUD's RPM bar
// (white fill with a short red tip), the RPM number with "rpm" on the left, "Gear" and the gear on the right.
// The pictures are tools/gauge_assets.py's (src/gauge_assets.h); this file only puts them together.
// No floating point, no 64-bit division: divisions by constants or through the 32-bit helpers (aeabi_div.c).
#pragma once
#include <stdint.h>
#include "gauge_assets.h"

namespace cpg {

enum { kW_ = 277, kH_ = 160 };

struct GaugeView {
    int rpm;        // < 0: not known (empty bar, "-")
    int bar16;      // 1.4.1_Test: the moving bar's own rpm x 16, eased by the caller (easeBar) so it glides between two values
    int gear;       // 1..8, 0: not known ("-"), 9 P, 10 R, 11 N (1.4.3_Test)
    bool flashOn;   // the blinking phase over the last threshold
    unsigned shift[2];  // the first light from, all blinking from (rpm; the default 3250, 5525: menu page 741)
    unsigned red;       // the red zone from (the menu's level; the yellow zone from shift[1]); 0: no zones
    bool hold;            // 1.4.4_Test: over shift[1] but no blinking: the RPM is falling, or fell after an upshift (RpmTrack)
    const uint8_t* bar;   // plugin/gauge_bar.png (277 x 160 RGBA: the fixed gauge), or 0: the built-in one
};

const uint8_t kAmb[3] = { 255, 255, 255 }, kRed[3] = { 235, 80, 50 }, kYel[3] = { 255, 200, 40 }, kGreen[3] = { 60, 220, 90 },
              kOff[3] = { 45, 45, 45 };

inline void put(uint8_t* bgra, unsigned off, const uint8_t* c, unsigned a) {
    uint8_t* q = bgra + off * 4;
    q[0] = (uint8_t)((q[0] * (255 - a) + c[2] * a) / 255);
    q[1] = (uint8_t)((q[1] * (255 - a) + c[1] * a) / 255);
    q[2] = (uint8_t)((q[2] * (255 - a) + c[0] * a) / 255);
}

inline void bits(uint8_t* bgra, const Bits& b, int x, int y, const uint8_t* c) {
    const uint8_t* p = kGaugeBits + b.at;
    for (int j = 0; j < b.h; j++) {
        int yy = y + b.dy + j;
        if (yy < 0 || yy >= kH_) continue;
        for (int i = 0; i < b.w; i++) {
            int xx = x + b.dx + i;
            unsigned a = p[j * b.w + i];
            if (a && xx >= 0 && xx < kW_) put(bgra, (unsigned)(yy * kW_ + xx), c, a);
        }
    }
}

// CDS driving.gear as GaugeView.gear: 5..12 = 1..8, 3 P, 2 R, 1 N; D without a gear (4) and the values between (0, 15): "-"
inline int gearView(int cds) {
    return cds >= 5 && cds <= 12 ? cds - 4 : cds == 3 ? 9 : cds == 2 ? 10 : cds == 1 ? 11 : 0;
}

// the bar's place for an rpm, in quarter pixels along it (gauge_assets.py rl())
inline unsigned rpmL4(int rpm) {
    if (rpm <= 0) return 0;
    if (rpm >= 8000) return kTot4;
    if (rpm <= 2000) return (unsigned)kLs4 * (unsigned)rpm / 2000u;
    return (unsigned)kLs4 + (unsigned)(kTot4 - kLs4) * (unsigned)(rpm - 2000) / 6000u;
}

// the lit count of the 10 lights: light i from shift[0] + (shift[1] - shift[0]) * i / 9
inline int litLights(int rpm, const unsigned* s) {
    if (rpm < (int)s[0]) return 0;
    int n = 0;
    for (int i = 0; i < 10; i++)
        if ((unsigned)rpm >= s[0] + (s[1] - s[0]) * (unsigned)i / 9u) n = i + 1;
    return n;
}

// the same for the moving bar: rpm x 16 to 1/64 pixels
inline int barL64(int r16) {
    if (r16 <= 0) return 0;
    if (r16 >= 8000 * 16) return kTot4 * 16;
    if (r16 <= 2000 * 16) return (int)((unsigned)kLs4 * (unsigned)r16 / 2000u);
    return kLs4 * 16 + (int)((unsigned)(kTot4 - kLs4) * (unsigned)(r16 - 2000 * 16) / 6000u);
}

// the bar's rpm x 16 after dt ms on its way to rpm: 3/4 of what is left every 40 ms (1.4.4_Test, the owner: it lagged behind the rev
// counter; 3/8 before, as G30-NEXTHUD's M TrackView needle)
inline int easeBar(int was16, int rpm, unsigned dt) {
    int to = (rpm > 0 ? rpm > 8000 ? 8000 : rpm : 0) * 16, left = to - was16;
    if (dt > 100u) dt = 100u;
    int k = (int)(dt * 192u / 40u);
    if (k > 256) k = 256;
    if (left > -160 && left < 160) return to;  // within 10 rpm
    return was16 + left * k / 256;
}

// 1.4.4_Test (the owner, 2026-12-23: the RPM behind the rev counter, the lights still blinking after an upshift). The car gives the RPM
// about ten times a second. Between two values it is carried on along its last slope, a little ahead for the way to the HUD (kLead, a
// guess: that part cannot be measured here), never more than kMost away from the last value. The blinking stops while the RPM falls,
// and after an upshift's fall it stays off until the RPM climbs again in the new gear.
// 1.4.6 (the car's log of 2026-12-24): driving.gear says the new gear 0.4 .. 0.7 s before the RPM falls. The blinking used to stop at the
// gear, came back 0.3 s later as the RPM still climbed and stopped again: now the gear only arms the hold and the fall starts it.
struct RpmTrack {
    enum { kLead = 60, kAhead = 160, kMost = 250, kFall = -100, kArm = 1500 };
    unsigned t, tUp, tHold;  // the last value's time; the upshift's; the start of the fall after it
    int rpm, slope;          // the last value (< 0: none); rpm in 100 ms
    int gear, low;           // 1..8 (0: not known); the lowest value since the fall began
    bool armed, held;        // an upshift whose fall has not come yet; that fall came

    void reset() { t = tUp = tHold = 0; rpm = -1; slope = gear = low = 0; armed = held = false; }
    // gearNow as GaugeView.gear; true: an upshift just now
    bool feed(unsigned now, unsigned at, int value, int gearNow) {
        bool up = false;
        if (value < 0) { rpm = -1; slope = 0; armed = held = false; }
        else if (rpm < 0 || at != t) {
            unsigned dt = at - t;
            slope = rpm >= 0 && dt >= 30u && dt <= 400u ? (value - rpm) * 100 / (int)dt : 0;
            rpm = value;
            t = at;
            if (value < low) low = value;
        }
        if (gearNow >= 1 && gearNow <= 8) {
            if (gear && gearNow > gear) {
                up = armed = true;
                tUp = now;
            } else if (gear && gearNow < gear) armed = held = false;
            gear = gearNow;
        } else gear = 0;
        if (armed && now - tUp >= (unsigned)kArm) armed = false;
        if (armed && slope <= kFall) {
            armed = false;
            held = true;
            tHold = now;
            low = value;
        }
        unsigned d = now - tHold;
        if (held && ((d >= 300u && rpm >= low + 100) || d >= 1500u)) held = false;
        return up;
    }
    bool hold() const { return held || slope <= kFall; }
    int shown(unsigned now) const {
        if (rpm < 0) return -1;
        unsigned d = now - t;
        if (d & 0x80000000u) d = 0;
        if (d > 300u || (slope > -30 && slope < 30)) return rpm;
        unsigned h = d + kLead > kAhead ? (unsigned)kAhead : d + kLead;
        int add = slope * (int)h / 100;
        if (add > kMost) add = kMost;
        if (add < -kMost) add = -kMost;
        int r = rpm + add;
        return r < 0 ? 0 : r > 8000 && rpm <= 8000 ? 8000 : r;
    }
};

inline const uint8_t* lightColour(int i) {
    return i < 4 ? kGreen : i < 7 ? kYel : kRed;
}

// the yellow zone from the blink point and the red zone from v.red (the menu), over the fill and under the bar's lines
inline void zones(uint8_t* bgra, const GaugeView& v) {
    if (!v.red || v.shift[1] >= v.red) return;
    unsigned y4 = rpmL4((int)v.shift[1]), r4 = rpmL4((int)v.red);
    for (unsigned k = 0; k < kZoneN; k++) {
        const FillPx& p = kGaugeZone[k];
        if (p.l4 < y4) continue;
        put(bgra, p.off, p.l4 < r4 ? kYel : kRed, p.a);
    }
}

inline void compose(uint8_t* bgra, const GaugeView& v) {
    for (unsigned i = 0; i < (unsigned)(kW_ * kH_); i++) {
        bgra[i * 4] = bgra[i * 4 + 1] = bgra[i * 4 + 2] = 0;
        bgra[i * 4 + 3] = 255;
    }
    // the lights
    {
        int lit = litLights(v.rpm, v.shift);
        bool all = v.rpm >= (int)v.shift[1] && !v.hold;
        for (unsigned k = 0; k < kLedN; k++) {
            const LedPx& p = kGaugeLed[k];
            const uint8_t* c = all ? (v.flashOn ? kRed : kOff) : (int)p.led < lit ? lightColour(p.led) : kOff;
            put(bgra, p.off, c, p.a);
        }
    }
    // the moving bar, drawn from each pixel's place along the bar: its end is soft (a pixel wide, moves in fractions of a pixel) and
    // square to the bar on the slanted part too; the last 4 px red. Then the zones, then the fixed gauge over them
    int end = barL64(v.rpm > 0 ? v.bar16 : 0);
    if (end > 0)
        for (unsigned k = 0; k < kFillN; k++) {
            const FillPx& p = kGaugeFill[k];
            int in = end - (int)p.l4 * 16;  // how far the end is past this pixel, 1/64 px
            if (in <= -32) continue;
            unsigned a = in >= 32 ? 256u : (unsigned)(in + 32) * 4u;
            int w = in - 256;  // past the red tip
            unsigned m = w >= 32 ? 256u : w <= -32 ? 0u : (unsigned)(w + 32) * 4u;  // how white
            uint8_t c[3];
            for (int i = 0; i < 3; i++) c[i] = (uint8_t)((kRed[i] * (256u - m) + kAmb[i] * m) >> 8);
            put(bgra, p.off, c, p.a * a >> 8);
        }
    zones(bgra, v);
    if (v.bar)
        for (unsigned o = 0; o < (unsigned)(kW_ * kH_); o++) {
            const uint8_t* q = v.bar + o * 4u;
            if (q[3]) put(bgra, o, q, q[3]);
        }
    for (unsigned k = 0; k < kStaticN; k++) {  // the built-in gauge; with the picture only the word Gear, which is not in it
        const StaticPx& p = kGaugeStatic[k];
        if (v.bar && !(p.off % (unsigned)kW_ >= 188u && p.off / (unsigned)kW_ >= 107u)) continue;
        uint8_t c[3] = { p.r, p.g, p.b };
        put(bgra, p.off, c, p.a);
    }
    // the RPM number (to 50 rpm) and "rpm"
    char d[6];
    int n = 0;
    if (v.rpm < 0) d[n++] = '-';
    else {
        unsigned r = ((unsigned)v.rpm + 25u) / 50u * 50u;
        if (r > 9999u) r = 9999u;
        char t[6];
        int m = 0;
        do { t[m++] = (char)('0' + r % 10u); r /= 10u; } while (r && m < 5);
        while (m) d[n++] = t[--m];
    }
    for (int i = 0; i < n; i++) bits(bgra, kSmall[d[i] == '-' ? 10 : d[i] - '0'], kSmallX + i * kSmallAdv, kSmallY, kAmb);
    bits(bgra, kWord[0], kSmallX + n * kSmallAdv - 1, kRpmWordY, kAmb);  // 51 + 16.8 n - 4.8 + 4, rounded
    bits(bgra, kBig[v.gear >= 9 && v.gear <= 11 ? v.gear : v.gear >= 1 && v.gear <= 8 ? v.gear - 1 : 8], kGearX, kGearY, kAmb);
}

}  // namespace cpg
