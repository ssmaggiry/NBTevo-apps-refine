// CPA Refine 1.3.2_Test - 1.3.3_Test: the safe-drive HUD widget's picture (the song screen), drawn into the KOMBI's HUD picture (277 x 160 BGRA).
// Layout (the owner's choices, 2026-12-20; tools/hudarea.py: safe area x 15..262, y 10..138, rows from 150 hidden):
//   left the album cover 80 px (or a white sixteenth note in its place);
//   right of it the title, at most 2 lines filled to the line's end ("..." when longer; the owner chose filling over breaking at
//   spaces), a title without Korean broken at spaces (1.3.3_Test, the owner: "Madeleine Lo / ve" no more; a word longer than the
//   line still breaks inside), top aligned with the cover; under it "- artist -" (bottom aligned with the cover), white (1.3.3_Test;
//   the time played at its right end until 1.3.2_Test);
//   under both the progress bar, 7 px, round ends: played white (grey while paused), the rest dark grey.
// Text: the bitmap fonts of widget_assets.h (Noto Sans CJK KR, Bold 22 / Bold 15 since 1.3.3_Test, Medium 13 before); a character
// they lack is a small box.
// No floating point, no 64-bit division (libcpprobe.so has only the 32-bit EABI helpers, aeabi_div.c).
#pragma once
#include <stdint.h>
#include <string.h>
#include "widget_assets.h"

namespace cpw {

enum { kW = 277, kH = 160, kCover = 80, kCoverX = 17, kCoverY = 28, kTextX = kCoverX + kCover + 10, kRight = 260 };
enum { kTitleBase1 = kCoverY + 19, kTitleLine = 26, kSmallBase = kCoverY + kCover - 3 };
enum { kBarY = kCoverY + kCover + 9, kBarH = 7, kBarX0 = kCoverX, kBarX1 = kRight };

struct WidgetView {
    char title[128], artist[128];
    unsigned pos_ms, dur_ms;  // the bar: dur_ms 0 = no bar (length unknown)
    bool playing, show_cover, show_artist, show_bar, show_time;
    const uint8_t* cover;  // kCover x kCover RGB, or 0: the note
    // POD (no constructor: no static constructors or guards in libcpprobe.so); init() sets the defaults
    void init() {
        title[0] = artist[0] = 0;
        pos_ms = dur_ms = 0;
        playing = show_cover = show_artist = show_bar = show_time = true;
        cover = 0;
    }
};

// UTF-8 -> code points (bad bytes skipped), at most cap
inline unsigned utf8Decode(const char* s, uint32_t* out, unsigned cap) {
    unsigned n = 0;
    const unsigned char* p = (const unsigned char*)s;
    while (*p && n < cap) {
        uint32_t c = *p;
        int more = c < 0x80 ? 0 : (c & 0xe0) == 0xc0 ? 1 : (c & 0xf0) == 0xe0 ? 2 : (c & 0xf8) == 0xf0 ? 3 : -1;
        if (more < 0) { p++; continue; }
        if (more) c &= 0x3f >> more;
        p++;
        bool ok = true;
        for (int k = 0; k < more; k++) {
            if ((*p & 0xc0) != 0x80) { ok = false; break; }
            c = (c << 6) | (*p++ & 0x3f);
        }
        if (!ok) continue;
        if (c == '\t' || c == '\n' || c == '\r') c = ' ';
        if (c < 0x20 || c == 0xfeff || (c >= 0x200b && c <= 0x200f)) continue;  // controls, BOM, zero width marks
        if (c == 0x3000) c = ' ';
        out[n++] = c;
    }
    return n;
}

inline const Glyph* findGlyph(const Font& f, uint32_t cp) {
    unsigned lo = 0, hi = f.n;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (f.g[mid].cp == cp) return &f.g[mid];
        if (f.g[mid].cp < cp) lo = mid + 1; else hi = mid;
    }
    return 0;
}

// the advance of a missing character: a box of 60 % of the font's height
inline int boxAdv(const Font& f) { return (f.asc * 6) / 10 + 1; }

inline int charAdv(const Font& f, uint32_t cp) {
    const Glyph* g = findGlyph(f, cp);
    return g ? g->adv : boxAdv(f);
}

inline int textWidth(const Font& f, const uint32_t* t, unsigned n) {
    int w = 0;
    for (unsigned i = 0; i < n; i++) w += charAdv(f, t[i]);
    return w;
}

class Canvas {
public:
    Canvas(uint8_t* bgra, int w, int h, int stride) : p_(bgra), w_(w), h_(h), s_(stride) {}
    void clear() {
        for (int y = 0; y < h_; y++) {
            uint8_t* r = p_ + (size_t)y * (size_t)s_;
            for (int x = 0; x < w_; x++) { r[x * 4] = r[x * 4 + 1] = r[x * 4 + 2] = 0; r[x * 4 + 3] = 255; }
        }
    }
    // blends grey level v (0..255) at coverage a (0..255)
    void blend(int x, int y, int v, int a) {
        if (x < 0 || y < 0 || x >= w_ || y >= h_ || a <= 0) return;
        uint8_t* q = p_ + (size_t)y * (size_t)s_ + (size_t)x * 4;
        for (int c = 0; c < 3; c++) q[c] = (uint8_t)((q[c] * (255 - a) + v * a) / 255);
    }
    void rgb(int x, int y, const uint8_t* c, int a) {
        if (x < 0 || y < 0 || x >= w_ || y >= h_ || a <= 0) return;
        uint8_t* q = p_ + (size_t)y * (size_t)s_ + (size_t)x * 4;
        q[0] = (uint8_t)((q[0] * (255 - a) + c[2] * a) / 255);  // BGRA
        q[1] = (uint8_t)((q[1] * (255 - a) + c[1] * a) / 255);
        q[2] = (uint8_t)((q[2] * (255 - a) + c[0] * a) / 255);
    }
    // draws code points from x on the baseline; returns the x after them
    int text(const Font& f, const uint32_t* t, unsigned n, int x, int base, int v) {
        for (unsigned i = 0; i < n; i++) {
            const Glyph* g = findGlyph(f, t[i]);
            if (!g) {  // a box
                int b = boxAdv(f) - 2, top = base - b;
                for (int k = 0; k < b; k++) {
                    blend(x + 1 + k, top, v, 200); blend(x + 1 + k, base - 1, v, 200);
                    blend(x + 1, top + k, v, 200); blend(x + b, top + k, v, 200);
                }
                x += boxAdv(f);
                continue;
            }
            const uint8_t* bits = f.bits + g->off;
            int rowb = (g->w + 1) / 2;
            for (int yy = 0; yy < g->h; yy++)
                for (int xx = 0; xx < g->w; xx++) {
                    int nib = bits[yy * rowb + xx / 2];
                    nib = (xx & 1) ? (nib & 15) : (nib >> 4);
                    if (nib) blend(x + g->x0 + xx, base + g->y0 + yy, v, nib * 17);
                }
            x += g->adv;
        }
        return x;
    }
    // the cover with rounded corners (radius 5)
    void cover(const uint8_t* rgb, int x0, int y0) {
        const int r = 5;
        for (int y = 0; y < kCover; y++)
            for (int x = 0; x < kCover; x++) {
                int a = 255;
                int cx = x < r ? r - x : x >= kCover - r ? x - (kCover - 1 - r) : 0;
                int cy = y < r ? r - y : y >= kCover - r ? y - (kCover - 1 - r) : 0;
                if (cx && cy) {  // inside a corner: coverage by the distance squared (r - 0.5 .. r + 0.5)
                    int d2 = cx * cx + cy * cy, in = (r - 1) * (r - 1), out = r * r + r;
                    a = d2 <= in ? 255 : d2 >= out ? 0 : 255 * (out - d2) / (out - in);
                }
                rgb_(x0 + x, y0 + y, rgb + (y * kCover + x) * 3, a);
            }
    }
    // the progress bar under the cover and the title: played white (grey while paused), the rest dark grey, round ends
    void bar(unsigned pos, unsigned dur, bool playing) {
        if (!dur) return;
        if (pos > dur) pos = dur;
        int len = kBarX1 - kBarX0 + 1;
        unsigned ps = pos / 1000u, ds = dur / 1000u;  // seconds: 32-bit products (len <= 244, a day at most)
        if (ds > 86400u) ds = 86400u;
        if (ps > ds) ps = ds;
        int fill = ds ? (int)(ps * (unsigned)len / ds) : 0;
        int on = playing ? 235 : 150;
        const int r = kBarH / 2;  // round ends: a half circle of the bar's height
        for (int y = 0; y < kBarH; y++)
            for (int x = 0; x < len; x++) {
                int a = 255;
                int cx = x < r ? r - x : x > len - 1 - r ? x - (len - 1 - r) : 0, cy = 2 * y - (kBarH - 1);  // cy in half pixels
                if (cx) {
                    int d2 = 4 * cx * cx + cy * cy, in = 4 * (r - 1) * (r - 1) + 1, out = (2 * r + 1) * (2 * r + 1);
                    a = d2 <= in ? 255 : d2 >= out ? 0 : 255 * (out - d2) / (out - in);
                }
                blend(kBarX0 + x, kBarY + y, x < fill ? on : 70, a);
            }
    }
    void note(int x0, int y0, int v) {
        for (int y = 0; y < kNoteSize; y++)
            for (int x = 0; x < kNoteSize; x++) blend(x0 + x, y0 + y, v, kNote[y * kNoteSize + x]);
    }

private:
    void rgb_(int x, int y, const uint8_t* c, int a) { rgb(x, y, c, a); }
    uint8_t* p_;
    int w_, h_, s_;
};

// Korean (or other CJK) in the title: lines filled to their end; none: broken at spaces (1.3.3_Test)
inline bool hasCjk(const uint32_t* t, unsigned n) {
    for (unsigned i = 0; i < n; i++) {
        uint32_t c = t[i];
        if ((c >= 0x1100 && c <= 0x11ff) || (c >= 0x2e80 && c <= 0x9fff) || (c >= 0xac00 && c <= 0xd7a3) || (c >= 0xf900 && c <= 0xfaff))
            return true;
    }
    return false;
}

// the title in at most 2 lines of width maxw: a title with Korean filled to the line's end (the owner, 1.3.2_Test), one without
// broken at its last space that fits (1.3.3_Test), else between characters; the second line ends in "..." (U+2026) when the rest
// does not fit. lines[k] = [start, end) into t; returns the line count; *dots: the last line needs "..."
inline int wrapTitle(const Font& f, const uint32_t* t, unsigned n, int maxw, unsigned st[2], unsigned en[2], bool* dots) {
    *dots = false;
    const bool words = !hasCjk(t, n);
    unsigned i = 0;
    while (i < n && t[i] == ' ') i++;
    int lines = 0;
    while (i < n && lines < 2) {
        int w = 0;
        unsigned j = i, lastSpace = 0;
        bool haveSpace = false;
        while (j < n) {
            int a = charAdv(f, t[j]);
            if (w + a > maxw) break;
            if (t[j] == ' ') { lastSpace = j; haveSpace = true; }
            w += a;
            j++;
        }
        unsigned end = j;
        // 1.3.3_Test: no Korean: the line ends at its last space when the next word does not fit (on the last line the "..." then
        // follows a whole word); one word longer than the line breaks inside it
        if (words && j < n && t[j] != ' ' && haveSpace && lastSpace > i)
            end = lastSpace;
        st[lines] = i;
        en[lines] = end;
        lines++;
        i = end;
        while (i < n && t[i] == ' ') i++;
    }
    if (i < n) {  // more than fits: the last line shortened to make room for "..."
        *dots = true;
        unsigned k = lines - 1;
        int dw = charAdv(f, 0x2026);
        while (en[k] > st[k] && textWidth(f, t + st[k], en[k] - st[k]) + dw > maxw) en[k]--;
        while (en[k] > st[k] && t[en[k] - 1] == ' ') en[k]--;
    }
    return lines;
}

inline unsigned fmtTime(unsigned ms, uint32_t* out) {
    unsigned s = ms / 1000, h = s / 3600, m = (s / 60) % 60, sec = s % 60;
    char b[16];
    unsigned n = 0;
    if (h) {
        b[n++] = (char)('0' + h % 10);
        b[n++] = ':';
        b[n++] = (char)('0' + m / 10);
    } else if (m >= 10) {
        b[n++] = (char)('0' + m / 10);
    }
    b[n++] = (char)('0' + m % 10);
    b[n++] = ':';
    b[n++] = (char)('0' + sec / 10);
    b[n++] = (char)('0' + sec % 10);
    for (unsigned i = 0; i < n; i++) out[i] = (uint32_t)(unsigned char)b[i];
    return n;
}

inline void compose(uint8_t* bgra, int w, int h, int stride, const WidgetView& v) {
    Canvas c(bgra, w, h, stride);
    c.clear();
    const int white = 240;
    if (v.show_cover && v.cover) c.cover(v.cover, kCoverX, kCoverY);
    else c.note(kCoverX + (kCover - kNoteSize) / 2, kCoverY + (kCover - kNoteSize) / 2, white);

    static uint32_t t[160];
    unsigned n = utf8Decode(v.title, t, 160);
    unsigned st[2], en[2];
    bool dots = false;
    int lines = wrapTitle(kFontTitle, t, n, kRight - kTextX, st, en, &dots);
    for (int k = 0; k < lines; k++) {
        int x = c.text(kFontTitle, t + st[k], en[k] - st[k], kTextX, kTitleBase1 + k * kTitleLine, white);
        if (dots && k == lines - 1) {
            uint32_t d = 0x2026;
            c.text(kFontTitle, &d, 1, x, kTitleBase1 + k * kTitleLine, white);
        }
    }

    int timeX = kRight;
    if (v.show_bar && v.dur_ms) c.bar(v.pos_ms, v.dur_ms, v.playing);
    if (v.show_time && v.dur_ms) {  // the time played, right aligned over the bar's right end (on the artist's line)
        uint32_t tt[12];
        unsigned tn = fmtTime(v.pos_ms, tt);
        timeX = kRight - textWidth(kFontSmall, tt, tn);
        c.text(kFontSmall, tt, tn, timeX, kSmallBase, white);
    }
    if (v.show_artist && v.artist[0]) {
        static uint32_t a[140];
        a[0] = '-';
        a[1] = ' ';
        unsigned an = 2 + utf8Decode(v.artist, a + 2, 130);
        int maxw = timeX - 8 - kTextX;
        uint32_t tail[2] = {' ', '-'};
        int tailw = textWidth(kFontSmall, tail, 2);
        bool cut = false;
        while (an > 2 && textWidth(kFontSmall, a, an) + tailw + (cut ? charAdv(kFontSmall, 0x2026) : 0) > maxw) { an--; cut = true; }
        if (cut) a[an++] = 0x2026;
        a[an++] = ' ';
        a[an++] = '-';
        c.text(kFontSmall, a, an, kTextX, kSmallBase, white);  // 1.3.3_Test: white (grey before), Bold 15
    }
}

}  // namespace cpw
