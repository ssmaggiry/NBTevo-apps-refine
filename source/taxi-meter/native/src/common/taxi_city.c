#include "taxi_city.h"

/* Little-endian, read by the byte: "DNG1", u32 names, i32 lat0, i32 lon0 (the south-west corner), u32 dlat, u32 dlon (a
 * cell), u32 rows, u32 runs, u32 first[rows + 1] (a row's first run), runs x { u16 column it begins at, u16 name + 1 or 0
 * for none }, names x char[32] (the city's number as text). The path is seen from native/, where every build runs. */
__asm__(".section .rodata\n"
        ".balign 4\n"
        ".globl taxi_city_map\n"
        ".hidden taxi_city_map\n"
        "taxi_city_map:\n"
        ".incbin \"src/common/taxi_city.bin\"\n"
        ".balign 4\n"
        ".previous\n");
extern const unsigned char taxi_city_map[] __attribute__((visibility("hidden")));

static unsigned u16(const unsigned char *p) { return p[0] | (unsigned)p[1] << 8; }
static unsigned u32(const unsigned char *p) { return u16(p) | u16(p + 2) << 16; }

int taxi_city_at(int lat, int lon) {
    const unsigned char *p = taxi_city_map, *runs;
    const int lat0 = (int)u32(p + 8), lon0 = (int)u32(p + 12);
    const unsigned rows = u32(p + 24);
    unsigned r, c, a, b, name;
    int v = 0;
    if (lat < lat0 || lon < lon0) return 0;
    r = (unsigned)(lat - lat0) / u32(p + 16);
    c = (unsigned)(lon - lon0) / u32(p + 20);
    if (r >= rows || c > 65535) return 0;
    runs = p + 32 + (rows + 1) * 4;
    a = u32(p + 32 + r * 4); b = u32(p + 36 + r * 4);      /* the last run that begins at c or before it */
    if (a == b || u16(runs + a * 4) > c) return 0;
    while (b - a > 1) {
        const unsigned m = a + (b - a) / 2;
        if (u16(runs + m * 4) <= c) a = m; else b = m;
    }
    name = u16(runs + a * 4 + 2);
    if (!name) return 0;
    for (p = runs + u32(p + 28) * 4 + (name - 1) * 32; *p >= '0' && *p <= '9'; ++p) v = v * 10 + (*p - '0');
    return v;
}

static int micro(const unsigned short *s, const char *key, int *out) {
    int i, k, n = 0, f = 0, d, neg;
    for (i = 0; s[i] && i < 2000; ++i) {
        if (s[i] != '"') continue;
        for (k = 0; key[k] && s[i + 1 + k] == (unsigned short)key[k]; ++k) {}
        if (!key[k] && s[i + 1 + k] == '"') break;
    }
    if (!s[i] || i >= 2000) return 0;
    for (i += 2 + k; s[i] == ' ' || s[i] == ':'; ++i) {}
    neg = s[i] == '-';
    if (neg) ++i;
    if (s[i] < '0' || s[i] > '9') return 0;
    for (; s[i] >= '0' && s[i] <= '9'; ++i) { n = n * 10 + (s[i] - '0'); if (n > 180) return 0; }
    if (s[i] == '.') ++i;
    for (d = 0; d < 6; ++d) f = f * 10 + (s[i] >= '0' && s[i] <= '9' ? s[i++] - '0' : 0);
    n = n * 1000000 + f;
    *out = neg ? -n : n;
    return 1;
}

int taxi_cds_position(const unsigned short *s, int *lat, int *lon) {
    return s && micro(s, "latitude", lat) && micro(s, "longitude", lon) && (*lat || *lon);
}
