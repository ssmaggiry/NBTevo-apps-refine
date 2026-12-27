#ifndef __QNX__
#define _POSIX_C_SOURCE 200809L   /* host builds; QNX headers expose these by default */
#endif
#include "mhd_update.h"
#include "mhd_log.h"
#include "mhd_time.h"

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

int mhd_sha256_file(const char *path, char hex[65]) {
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

void mhd_read_version(const char *dir, char *out, unsigned size) {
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

static const char *const kRequired[] = {"libMhdMaps.so", "MhdMaps.xml", "MhdMaps.manifest", "MhdMaps_ALL_Images.zip", 0};
/* v1.5.4 packages carry their own workers (built from the iDriveDeck sources in src/workers, so MhdMaps also runs
 * without iDriveDeck). A package without them (v1.5.3 and earlier) still keeps the installed ones; gateway-ip.txt is always kept. */
static const char *const kOptional[] = {"mhd-maps-qnx", "exhaust-flap-worker-qnx", 0};
static const char *const kCarry[] = {"mhd-maps-qnx", "exhaust-flap-worker-qnx", "gateway-ip.txt", 0};
enum { MAX_FILES = 12 };

typedef struct { char name[64]; char hash[65]; } entry;

static int allowed(const char *name) {
    int i;
    if (!strcmp(name, "VERSION")) return 1;
    for (i = 0; kRequired[i]; ++i) if (!strcmp(name, kRequired[i])) return 1;
    for (i = 0; kOptional[i]; ++i) if (!strcmp(name, kOptional[i])) return 1;
    return 0;
}

/* SHA256SUMS: "<64 hex>  MhdMaps/<name>" (sha256sum's format; "*" binary marker accepted). */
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
        if (strncmp(name, "MhdMaps/", 8)) goto bad;
        name += 8;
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
    return strstr(buf, "<name>MhdMaps</name>") && strstr(buf, "<id>103</id>");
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

/* v1.5.4: after a good install only the newest backup (the version just replaced) stays in PluginBackups: the older
 * MhdMaps-<time> folders are removed (until v1.5.3 every update left one there for good). Only folders named
 * MhdMaps-... are touched, and only the files and folders inside them (two levels: a plugin folder is flat). */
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
        if (!strncmp(de->d_name, "MhdMaps-", 8) && strlen(de->d_name) < sizeof names[0]) fmt(names[n++], sizeof names[0], "%s", de->d_name);
    closedir(d);
    for (i = 0; i < n; ++i) {
        fmt(p, sizeof p, "%s/%s", backups, names[i]);
        if (!strcmp(p, keep) || !is_dir(p)) continue;
        rm_rf(p, 0);
        if (!is_dir(p)) ++gone;
    }
    return gone;
}

/* v1.5.3: the package is any folder holding SHA256SUMS and MhdMaps/VERSION, at the stick's top or up to two folders
 * down, so the folder unpacked from the release zip goes onto the stick as it is (the old MhdMaps_update and
 * MhdMaps_update/MhdMaps_update are found the same way). When there are several, the highest VERSION wins. */
typedef struct { char dir[300]; char version[32]; int found; } package;

/* Compares dotted versions ("1.5.10" > "1.5.9"); a part that is not a number counts as 0. */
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
    char sums[400], plug[400], v[32];
    fmt(sums, sizeof sums, "%s/SHA256SUMS", dir);
    fmt(plug, sizeof plug, "%s/MhdMaps/VERSION", dir);
    if (strlen(dir) >= sizeof best->dir || !is_file(sums) || !is_file(plug)) return;
    fmt(plug, sizeof plug, "%s/MhdMaps", dir);
    mhd_read_version(plug, v, sizeof v);
    if (best->found && version_cmp(v, best->version) <= 0) return;
    fmt(best->dir, sizeof best->dir, "%s", dir);
    fmt(best->version, sizeof best->version, "%s", v);
    best->found = 1;
}

/* Folders not worth opening: hidden ones, the stick's system folders, our own log folder, the plugin folder. */
static int skip_dir(const char *name) {
    return name[0] == '.' || !strcmp(name, "System Volume Information") || !strcmp(name, "$RECYCLE.BIN") ||
           !strcmp(name, MHD_USB_LOG_FOLDER) || !strcmp(name, MHD_USB_LOGS) || !strcmp(name, "MhdMaps");
}

static void search(const char *dir, int depth, package *best) {
    DIR *d;
    struct dirent *e;
    consider(dir, best);
    if (depth == 0 || (d = opendir(dir)) == 0) return;
    while ((e = readdir(d)) != 0) {
        char sub[400];
        if (skip_dir(e->d_name)) continue;
        if (strlen(dir) + 1 + strlen(e->d_name) >= sizeof sub) continue;
        fmt(sub, sizeof sub, "%s/%s", dir, e->d_name);
        if (is_dir(sub)) search(sub, depth - 1, best);
    }
    closedir(d);
}

static int find_package(const char *mount, char *pkg, size_t size) {
    package best;
    memset(&best, 0, sizeof best);
    search(mount, 2, &best);
    if (!best.found) return 0;
    fmt(pkg, size, "%s", best.dir);
    return 1;
}

/* ------------------------------------------------------------------------------------------------ update */
#ifdef MHD_UPDATE_TESTING
int mhd_update_fail_swap;   /* host tests: make the stage -> live move fail once */
#define SWAP_RENAME(a, b) (mhd_update_fail_swap ? (mhd_update_fail_swap = 0, errno = EXDEV, -1) : rename(a, b))
#else
#define SWAP_RENAME(a, b) rename(a, b)
#endif
mhd_update_result mhd_update_from_usb(const mhd_update_paths *p, char *version, unsigned version_size,
                                        char *detail, unsigned detail_size) {
    char mounts[8][128], pkg[300], src[300], path[400], stage[300], live[300], backup[300], when[32], hex[65];
    entry e[MAX_FILES];
    int count, i, m, found = 0;
    fmt(version, version_size, "?");
    fmt(detail, detail_size, "");

    count = mhd_usb_mounts(p->roots, mounts, 8);
    if (count == 0) { fmt(detail, detail_size, "no USB stick"); return MHD_UPD_NO_STICK; }
    for (m = 0; m < count && !found; ++m) found = find_package(mounts[m], pkg, sizeof pkg);
    if (!found) { fmt(detail, detail_size, "no MhdMaps update folder on the stick"); return MHD_UPD_NOT_FOUND; }

    /* 1. checks on the stick: nothing on the head unit is touched yet */
    fmt(path, sizeof path, "%s/SHA256SUMS", pkg);
    if (!read_list(path, e, &count, detail, detail_size)) return MHD_UPD_BAD_LIST;
    fmt(src, sizeof src, "%s/MhdMaps", pkg);
    for (i = 0; i < count; ++i) {
        fmt(path, sizeof path, "%s/%s", src, e[i].name);
        if (!is_file(path)) { fmt(detail, detail_size, "%s is missing", e[i].name); return MHD_UPD_MISSING; }
        if (!mhd_sha256_file(path, hex) || strcmp(hex, e[i].hash)) {
            fmt(detail, detail_size, "checksum of %s does not match", e[i].name);
            return MHD_UPD_CHECKSUM;
        }
    }
    for (i = 0; i < count; ++i) {
        if (strcmp(e[i].name, "libMhdMaps.so") && strcmp(e[i].name, "mhd-maps-qnx") &&
            strcmp(e[i].name, "exhaust-flap-worker-qnx")) continue;
        fmt(path, sizeof path, "%s/%s", src, e[i].name);
        if (!arm_elf(path)) { fmt(detail, detail_size, "%s is not a 32-bit ARM file", e[i].name); return MHD_UPD_NOT_ARM; }
    }
    fmt(path, sizeof path, "%s/MhdMaps.manifest", src);
    if (!manifest_ok(path)) { fmt(detail, detail_size, "the manifest is not MhdMaps' (connector 103)"); return MHD_UPD_WRONG_APP; }

    /* 2. stage on the head unit and hash again */
    mkdir(p->data, 0755);
    fmt(stage, sizeof stage, "%s/stage", p->data);
    remove_tree(stage, e, count);
    if (mkdir(stage, 0755) != 0 && errno != EEXIST) { fmt(detail, detail_size, "cannot make %s", stage); return MHD_UPD_COPY; }
    for (i = 0; i < count; ++i) {
        char to[400];
        fmt(path, sizeof path, "%s/%s", src, e[i].name);
        fmt(to, sizeof to, "%s/%s", stage, e[i].name);
        if (!copy_file(path, to) || !mhd_sha256_file(to, hex) || strcmp(hex, e[i].hash)) {
            fmt(detail, detail_size, "copy of %s failed or differs", e[i].name);
            remove_tree(stage, e, count);
            return MHD_UPD_COPY;
        }
        chmod(to, strstr(e[i].name, "-qnx") ? 0755 : 0644);
    }
    /* carry over what the package leaves out: the iDriveDeck workers and the gateway address */
    fmt(live, sizeof live, "%s/MhdMaps", p->plugins);
    for (i = 0; kCarry[i] && count < MAX_FILES; ++i) {
        char from[400], to[400];
        int j;
        for (j = 0; j < count && strcmp(e[j].name, kCarry[i]); ++j) {}
        if (j < count) continue;                                 /* the package has its own */
        fmt(from, sizeof from, "%s/%s", live, kCarry[i]);
        if (!is_file(from)) continue;
        fmt(to, sizeof to, "%s/%s", stage, kCarry[i]);
        fmt(e[count].name, sizeof e[count].name, "%s", kCarry[i]);
        e[count].hash[0] = 0;
        ++count;                                                 /* so a failed update removes it too */
        if (!copy_file(from, to)) {
            fmt(detail, detail_size, "cannot keep %s", kCarry[i]);
            remove_tree(stage, e, count);
            return MHD_UPD_COPY;
        }
        chmod(to, strstr(kCarry[i], "-qnx") ? 0755 : 0644);
    }
    for (i = 0; kOptional[i]; ++i) {                             /* the workers must exist one way or the other */
        fmt(path, sizeof path, "%s/%s", stage, kOptional[i]);
        if (!is_file(path)) {
            fmt(detail, detail_size, "%s is neither in the package nor installed", kOptional[i]);
            remove_tree(stage, e, count);
            return MHD_UPD_MISSING;
        }
    }

    /* 3. swap: live -> backup, stage -> live; the backup goes back if the second move fails */
    if (p->stamp) fmt(when, sizeof when, "%s", p->stamp);
    else {
        time_t now = time(0);
        struct tm tmv;
        if (mhd_kst(now, &tmv)) strftime(when, sizeof when, "%Y%m%d-%H%M%S", &tmv);
        else fmt(when, sizeof when, "manual");
    }
    mkdir(p->backups, 0755);
    fmt(backup, sizeof backup, "%s/MhdMaps-%s", p->backups, when);
    for (i = 1; is_dir(backup) && i < 100; ++i) fmt(backup, sizeof backup, "%s/MhdMaps-%s-%d", p->backups, when, i);
    if (is_dir(live) && rename(live, backup) != 0) {
        fmt(detail, detail_size, "cannot move the installed folder aside (%s)", strerror(errno));
        remove_tree(stage, e, count);
        return MHD_UPD_SWAP;
    }
    if (SWAP_RENAME(stage, live) != 0) {
        int err = errno;
        if (is_dir(backup) && rename(backup, live) == 0) {
            fmt(detail, detail_size, "cannot move the new folder in (%s); the previous version is back", strerror(err));
            remove_tree(stage, e, count);
            return MHD_UPD_SWAP_RESTORED;
        }
        fmt(detail, detail_size, "cannot move the new folder in (%s); previous version in %s", strerror(err), backup);
        return MHD_UPD_SWAP;
    }
    mhd_read_version(live, version, version_size);
    i = prune_backups(p->backups, backup);
    fmt(detail, detail_size, "installed %s from %s; previous version in %s; %d older backup%s removed", version, pkg, backup,
        i, i == 1 ? "" : "s");
    return MHD_UPD_OK;
}
