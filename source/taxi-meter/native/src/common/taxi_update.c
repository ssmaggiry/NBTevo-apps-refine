#ifndef __QNX__
#define _POSIX_C_SOURCE 200809L   /* host builds; QNX headers expose these by default */
#endif
#include "taxi_update.h"
#include "taxi_time.h"
#include "taxi_log.h"

#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* ------------------------------------------------------------------------------------------------ SHA-256 */
typedef struct { uint32_t h[8]; uint64_t bits; unsigned char buf[64]; unsigned used; } sha256_ctx;

static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))

static void sha256_block(sha256_ctx *c, const unsigned char *p) {
    uint32_t w[64], a, b, d, e, f, g, h, cc, t1, t2;
    int i;
    for (i = 0; i < 16; ++i)
        w[i] = (uint32_t)p[4 * i] << 24 | (uint32_t)p[4 * i + 1] << 16 | (uint32_t)p[4 * i + 2] << 8 | p[4 * i + 3];
    for (i = 16; i < 64; ++i) {
        uint32_t s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3);
        uint32_t s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
        w[i] = w[i - 16] + s0 + w[i - 7] + s1;
    }
    a = c->h[0]; b = c->h[1]; cc = c->h[2]; d = c->h[3]; e = c->h[4]; f = c->h[5]; g = c->h[6]; h = c->h[7];
    for (i = 0; i < 64; ++i) {
        t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
        t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & cc) ^ (b & cc));
        h = g; g = f; f = e; e = d + t1; d = cc; cc = b; b = a; a = t1 + t2;
    }
    c->h[0] += a; c->h[1] += b; c->h[2] += cc; c->h[3] += d; c->h[4] += e; c->h[5] += f; c->h[6] += g; c->h[7] += h;
}

static void sha256_init(sha256_ctx *c) {
    static const uint32_t iv[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
                                   0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(c->h, iv, sizeof iv);
    c->bits = 0;
    c->used = 0;
}

static void sha256_update(sha256_ctx *c, const unsigned char *p, size_t n) {
    c->bits += (uint64_t)n * 8;
    while (n) {
        size_t take = 64 - c->used;
        if (take > n) take = n;
        memcpy(c->buf + c->used, p, take);
        c->used += (unsigned)take; p += take; n -= take;
        if (c->used == 64) { sha256_block(c, c->buf); c->used = 0; }
    }
}

static void sha256_final(sha256_ctx *c, char hex[65]) {
    static const char digits[] = "0123456789abcdef";
    uint64_t bits = c->bits;
    unsigned char pad = 0x80, len[8];
    int i;
    sha256_update(c, &pad, 1);
    pad = 0;
    while (c->used != 56) sha256_update(c, &pad, 1);
    for (i = 0; i < 8; ++i) len[i] = (unsigned char)(bits >> (56 - 8 * i));
    sha256_update(c, len, 8);
    for (i = 0; i < 32; ++i) {
        unsigned char byte = (unsigned char)(c->h[i / 4] >> (24 - 8 * (i % 4)));
        hex[2 * i] = digits[byte >> 4];
        hex[2 * i + 1] = digits[byte & 15];
    }
    hex[64] = 0;
}

int taxi_sha256_file(const char *path, char hex[65]) {
    unsigned char buf[4096];
    size_t n;
    sha256_ctx c;
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    sha256_init(&c);
    while ((n = fread(buf, 1, sizeof buf, f)) > 0) sha256_update(&c, buf, n);
    if (ferror(f)) { fclose(f); return 0; }
    fclose(f);
    sha256_final(&c, hex);
    return 1;
}

/* ------------------------------------------------------------------------------------------------ helpers */
static void fmt(char *buf, size_t size, const char *format, ...) {
    va_list ap;
    va_start(ap, format);
    vsnprintf(buf, size, format, ap);
    va_end(ap);
}

static int is_dir(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISDIR(st.st_mode); }
static int is_file(const char *p) { struct stat st; return stat(p, &st) == 0 && S_ISREG(st.st_mode); }

void taxi_read_version(const char *dir, char *out, unsigned size) {
    char p[300];
    FILE *f;
    size_t n;
    fmt(p, sizeof p, "%s/VERSION", dir);
    fmt(out, size, "?");
    f = fopen(p, "r");
    if (!f) return;
    if (fgets(out, (int)size, f)) {
        n = strlen(out);
        while (n && (out[n - 1] == '\n' || out[n - 1] == '\r' || out[n - 1] == ' ')) out[--n] = 0;
        if (!n) fmt(out, size, "?");
    }
    fclose(f);
}

static const char *const kRequired[] = {"libTaxiMeter.so", "shift-deck-qnx", "TaxiMeter.xml", "TaxiMeter.manifest",
                                        "TaxiMeter_ALL_Images.zip", 0};
enum { MAX_FILES = 8 };

typedef struct { char name[64]; char hash[65]; } entry;

static int allowed(const char *name) {
    int i;
    if (!strcmp(name, "VERSION")) return 1;
    for (i = 0; kRequired[i]; ++i) if (!strcmp(name, kRequired[i])) return 1;
    return 0;
}

/* SHA256SUMS: "<64 hex>  TaxiMeter/<name>" (sha256sum's format; "*" binary marker accepted). */
static int read_list(const char *path, entry *e, int *n, char *detail, unsigned dsize) {
    char line[256];
    FILE *f = fopen(path, "r");
    int i, j;
    *n = 0;
    if (!f) { fmt(detail, dsize, "SHA256SUMS cannot be read"); return 0; }
    while (fgets(line, sizeof line, f)) {
        char *name;
        size_t len = strlen(line);
        while (len && (line[len - 1] == '\n' || line[len - 1] == '\r')) line[--len] = 0;
        if (!len) continue;
        if (len < 66 + 10 || line[64] != ' ' || (line[65] != ' ' && line[65] != '*')) goto bad;
        for (i = 0; i < 64; ++i)
            if (!((line[i] >= '0' && line[i] <= '9') || (line[i] >= 'a' && line[i] <= 'f'))) goto bad;
        name = line + 66;
        if (strncmp(name, "TaxiMeter/", 10)) goto bad;
        name += 10;
        if (strchr(name, '/') || !allowed(name) || *n >= MAX_FILES) goto bad;
        for (j = 0; j < *n; ++j) if (!strcmp(e[j].name, name)) goto bad;
        memcpy(e[*n].hash, line, 64); e[*n].hash[64] = 0;
        fmt(e[*n].name, sizeof e[*n].name, "%s", name);
        ++*n;
    }
    fclose(f);
    for (i = 0; kRequired[i]; ++i) {
        for (j = 0; j < *n && strcmp(e[j].name, kRequired[i]); ++j) {}
        if (j == *n) { fmt(detail, dsize, "SHA256SUMS does not list %s", kRequired[i]); return 0; }
    }
    return 1;
bad:
    fclose(f);
    fmt(detail, dsize, "SHA256SUMS line not understood: %.80s", line);
    return 0;
}

static int arm_elf(const char *path) {
    unsigned char h[20];
    FILE *f = fopen(path, "rb");
    size_t n;
    if (!f) return 0;
    n = fread(h, 1, sizeof h, f);
    fclose(f);
    return n == sizeof h && h[0] == 0x7f && h[1] == 'E' && h[2] == 'L' && h[3] == 'F' && h[4] == 1 && h[5] == 1 &&
           h[18] == 0x28 && h[19] == 0;
}

static int manifest_ok(const char *path) {
    char buf[2048];
    size_t n;
    FILE *f = fopen(path, "r");
    if (!f) return 0;
    n = fread(buf, 1, sizeof buf - 1, f);
    fclose(f);
    buf[n] = 0;
    return strstr(buf, "<name>TaxiMeter</name>") && strstr(buf, "<id>150</id>");
}

static int copy_file(const char *from, const char *to) {
    char buf[4096];
    size_t n;
    int ok = 1, fd;
    FILE *in = fopen(from, "rb"), *out;
    if (!in) return 0;
    out = fopen(to, "wb");
    if (!out) { fclose(in); return 0; }
    while ((n = fread(buf, 1, sizeof buf, in)) > 0)
        if (fwrite(buf, 1, n, out) != n) { ok = 0; break; }
    if (ferror(in)) ok = 0;
    fclose(in);
    if (fflush(out) != 0) ok = 0;
    fd = fileno(out);
    if (fd >= 0 && fsync(fd) != 0) ok = 0;
    if (fclose(out) != 0) ok = 0;
    return ok;
}

static void remove_tree(const char *dir, const entry *e, int n) {   /* only the names we put there */
    char p[400];
    int i;
    for (i = 0; i < n; ++i) { fmt(p, sizeof p, "%s/%s", dir, e[i].name); unlink(p); }
    rmdir(dir);
}

/* v1.7.3: after a good install only the newest backup (the version just replaced) stays in PluginBackups: the older
 * TaxiMeter-<time> folders are removed (until v1.7.2 every update left one there for good). Only folders named
 * TaxiMeter-... are touched, and only the files and folders inside them (two levels: a plugin folder is flat). */
static void rm_rf(const char *dir, int depth) {
    DIR *d = opendir(dir);
    struct dirent *de;
    char p[700];
    if (d) {
        while ((de = readdir(d)) != 0) {
            if (!strcmp(de->d_name, ".") || !strcmp(de->d_name, "..")) continue;
            fmt(p, sizeof p, "%s/%s", dir, de->d_name);
            if (is_dir(p)) { if (depth < 2) rm_rf(p, depth + 1); }
            else unlink(p);
        }
        closedir(d);
    }
    rmdir(dir);
}
static int prune_backups(const char *backups, const char *keep) {
    DIR *d = opendir(backups);
    struct dirent *de;
    char names[64][128], p[700];
    int n = 0, i, gone = 0;
    if (!d) return 0;
    while ((de = readdir(d)) != 0 && n < 64)
        if (!strncmp(de->d_name, "TaxiMeter-", 10) && strlen(de->d_name) < sizeof names[0]) fmt(names[n++], sizeof names[0], "%s", de->d_name);
    closedir(d);
    for (i = 0; i < n; ++i) {
        fmt(p, sizeof p, "%s/%s", backups, names[i]);
        if (!strcmp(p, keep) || !is_dir(p)) continue;
        rm_rf(p, 0);
        if (!is_dir(p)) ++gone;
    }
    return gone;
}

/* v1.7.2: the package is any folder holding SHA256SUMS and TaxiMeter/VERSION, at the stick's top or up to two
 * folders down, so the folder unpacked from the release zip can go onto the stick as it is (whatever its name; the
 * old TaxiMeter_update and TaxiMeter_update/TaxiMeter_update are found the same way). When there are several, the
 * highest VERSION wins (the first found on a tie). */
typedef struct { char dir[512]; char version[32]; int found; } package;

/* Compares dotted versions ("1.7.10" > "1.7.9"); a part that is not a number counts as 0. */
static int version_cmp(const char *a, const char *b) {
    while (*a || *b) {
        long x = 0, y = 0;
        while (isdigit((unsigned char)*a)) x = x * 10 + (*a++ - '0');
        while (isdigit((unsigned char)*b)) y = y * 10 + (*b++ - '0');
        if (x != y) return x < y ? -1 : 1;
        while (*a && *a != '.') ++a;
        while (*b && *b != '.') ++b;
        if (*a == '.') ++a;
        if (*b == '.') ++b;
    }
    return 0;
}

static void consider(const char *dir, package *best) {
    char sums[600], plug[600], v[32];
    fmt(sums, sizeof sums, "%s/SHA256SUMS", dir);
    fmt(plug, sizeof plug, "%s/TaxiMeter/VERSION", dir);
    if (strlen(dir) >= sizeof best->dir || !is_file(sums) || !is_file(plug)) return;
    fmt(plug, sizeof plug, "%s/TaxiMeter", dir);
    taxi_read_version(plug, v, sizeof v);
    if (best->found && version_cmp(v, best->version) <= 0) return;
    fmt(best->dir, sizeof best->dir, "%s", dir);
    fmt(best->version, sizeof best->version, "%s", v);
    best->found = 1;
}

/* Folders not worth opening: hidden ones, the stick's system folders, our own log folder, the plugin folder. */
static int skip_dir(const char *name) {
    return name[0] == '.' || !strcmp(name, "System Volume Information") || !strcmp(name, "$RECYCLE.BIN") ||
           !strcmp(name, TAXI_USB_LOGS) || !strcmp(name, "Taxi Meter Log") || !strcmp(name, "TaxiMeter");
}

static void search(const char *dir, int depth, package *best) {
    DIR *d;
    struct dirent *e;
    consider(dir, best);
    if (depth == 0 || (d = opendir(dir)) == 0) return;
    while ((e = readdir(d)) != 0) {
        char sub[512];
        if (skip_dir(e->d_name)) continue;
        if (strlen(dir) + 1 + strlen(e->d_name) >= sizeof sub) continue;
        fmt(sub, sizeof sub, "%s/%s", dir, e->d_name);
        if (is_dir(sub)) search(sub, depth - 1, best);
    }
    closedir(d);
}

/* ------------------------------------------------------------------------------------------------ update */
#ifdef TAXI_UPDATE_TESTING
int taxi_update_fail_swap;   /* host tests: make the stage -> live move fail once */
#define SWAP_RENAME(a, b) (taxi_update_fail_swap ? (taxi_update_fail_swap = 0, errno = EXDEV, -1) : rename(a, b))
#else
#define SWAP_RENAME(a, b) rename(a, b)
#endif
taxi_update_result taxi_update_from_usb(const taxi_update_paths *p, char *version, unsigned version_size,
                                        char *detail, unsigned detail_size) {
    char mounts[8][128], src[600], path[700], stage[300], live[300], backup[300], when[32], hex[65];
    const char *pkg;
    package best;
    entry e[MAX_FILES];
    int count, i, m;
    fmt(version, version_size, "?");
    fmt(detail, detail_size, "");

    count = taxi_usb_mounts(p->roots, mounts, 8);
    if (count == 0) { fmt(detail, detail_size, "no USB stick"); return TAXI_UPD_NO_STICK; }
    memset(&best, 0, sizeof best);
    for (m = 0; m < count; ++m) search(mounts[m], 2, &best);
    if (!best.found) { fmt(detail, detail_size, "no TaxiMeter package on the stick"); return TAXI_UPD_NOT_FOUND; }
    pkg = best.dir;

    /* 1. checks on the stick: nothing on the head unit is touched yet */
    fmt(path, sizeof path, "%s/SHA256SUMS", pkg);
    if (!read_list(path, e, &count, detail, detail_size)) return TAXI_UPD_BAD_LIST;
    fmt(src, sizeof src, "%s/TaxiMeter", pkg);
    for (i = 0; i < count; ++i) {
        fmt(path, sizeof path, "%s/%s", src, e[i].name);
        if (!is_file(path)) { fmt(detail, detail_size, "%s is missing", e[i].name); return TAXI_UPD_MISSING; }
        if (!taxi_sha256_file(path, hex) || strcmp(hex, e[i].hash)) {
            fmt(detail, detail_size, "checksum of %s does not match", e[i].name);
            return TAXI_UPD_CHECKSUM;
        }
    }
    fmt(path, sizeof path, "%s/libTaxiMeter.so", src);
    if (!arm_elf(path)) { fmt(detail, detail_size, "libTaxiMeter.so is not a 32-bit ARM file"); return TAXI_UPD_NOT_ARM; }
    fmt(path, sizeof path, "%s/shift-deck-qnx", src);
    if (!arm_elf(path)) { fmt(detail, detail_size, "shift-deck-qnx is not a 32-bit ARM file"); return TAXI_UPD_NOT_ARM; }
    fmt(path, sizeof path, "%s/TaxiMeter.manifest", src);
    if (!manifest_ok(path)) { fmt(detail, detail_size, "the manifest is not TaxiMeter's (connector 150)"); return TAXI_UPD_WRONG_APP; }

    /* 2. stage on the head unit and hash again */
    mkdir(p->data, 0755);
    fmt(stage, sizeof stage, "%s/stage", p->data);
    remove_tree(stage, e, count);
    if (mkdir(stage, 0755) != 0 && errno != EEXIST) { fmt(detail, detail_size, "cannot make %s", stage); return TAXI_UPD_COPY; }
    for (i = 0; i < count; ++i) {
        char to[400];
        fmt(path, sizeof path, "%s/%s", src, e[i].name);
        fmt(to, sizeof to, "%s/%s", stage, e[i].name);
        if (!copy_file(path, to) || !taxi_sha256_file(to, hex) || strcmp(hex, e[i].hash)) {
            fmt(detail, detail_size, "copy of %s failed or differs", e[i].name);
            remove_tree(stage, e, count);
            return TAXI_UPD_COPY;
        }
        chmod(to, strcmp(e[i].name, "shift-deck-qnx") ? 0644 : 0755);
    }

    /* 3. swap: live -> backup, stage -> live; the backup goes back if the second move fails */
    if (p->stamp) fmt(when, sizeof when, "%s", p->stamp);
    else {
        time_t now = time(0);
        struct tm tmv;
        if (taxi_kst(now, &tmv)) strftime(when, sizeof when, "%Y%m%d-%H%M%S", &tmv);
        else fmt(when, sizeof when, "manual");
    }
    fmt(live, sizeof live, "%s/TaxiMeter", p->plugins);
    mkdir(p->backups, 0755);
    fmt(backup, sizeof backup, "%s/TaxiMeter-%s", p->backups, when);
    for (i = 1; is_dir(backup) && i < 100; ++i) fmt(backup, sizeof backup, "%s/TaxiMeter-%s-%d", p->backups, when, i);
    if (is_dir(live) && rename(live, backup) != 0) {
        fmt(detail, detail_size, "cannot move the installed folder aside (%s)", strerror(errno));
        remove_tree(stage, e, count);
        return TAXI_UPD_SWAP;
    }
    if (SWAP_RENAME(stage, live) != 0) {
        int err = errno;
        if (is_dir(backup) && rename(backup, live) == 0) {
            fmt(detail, detail_size, "cannot move the new folder in (%s); the previous version is back", strerror(err));
            remove_tree(stage, e, count);
            return TAXI_UPD_SWAP_RESTORED;
        }
        fmt(detail, detail_size, "cannot move the new folder in (%s); previous version in %s", strerror(err), backup);
        return TAXI_UPD_SWAP;
    }
    taxi_read_version(live, version, version_size);
    i = prune_backups(p->backups, backup);
    fmt(detail, detail_size, "installed %s from %s; previous version in %s; %d older backup%s removed", version, pkg, backup,
        i, i == 1 ? "" : "s");
    return TAXI_UPD_OK;
}
