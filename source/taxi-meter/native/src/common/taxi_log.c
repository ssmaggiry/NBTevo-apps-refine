#ifndef __QNX__
#define _POSIX_C_SOURCE 200809L   /* host builds; QNX headers expose these by default */
#endif
#include "taxi_log.h"
#include "taxi_time.h"

#include <ctype.h>
#include <stdarg.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

/* Paths are built with this instead of snprintf: a cut path simply fails to open, which every caller handles. */
static void fmt(char *buf, size_t size, const char *format, ...) {
    va_list ap;
    va_start(ap, format);
    vsnprintf(buf, size, format, ap);
    va_end(ap);
}

static void make_dir(const char *path) {
    if (mkdir(path, 0755) != 0 && errno != EEXIST) { /* reported by the open below */ }
}

/* v1.8.1 (the owner, 2026-12-21: a few iDrive restarts in a row, as after a USB update, pushed the drive's log out of the kept ones):
 * a start whose log spans under TAXI_LOG_SHORT_S seconds (first to last line) does not take a place of its own; the next start
 * goes on in the same file after a "--- next start" line. Nothing is lost: a quiet long start is only merged with the next one.
 * Not for a log past half the cap (the next start must have room), nor one whose times cannot be read. */
static long day_number(int y, int m, int d) {   /* days since 1970-01-01 (proleptic Gregorian) */
    long era, yoe, doy, doe;
    y -= m <= 2;
    era = (y >= 0 ? y : y - 399) / 400;
    yoe = y - era * 400;
    doy = (153L * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
    doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
    return era * 146097 + doe - 719468;
}

static int line_time(const char *s, long *t) {   /* "YYYY-MM-DD HH:MM:SS ..." -> seconds */
    int y, mo, d, h, mi, se, i;
    static const char shape[] = "dddd-dd-dd dd:dd:dd";
    for (i = 0; shape[i]; ++i)
        if (shape[i] == 'd' ? !isdigit((unsigned char)s[i]) : s[i] != shape[i]) return 0;
    if (sscanf(s, "%4d-%2d-%2d %2d:%2d:%2d", &y, &mo, &d, &h, &mi, &se) != 6) return 0;
    if (mo < 1 || mo > 12 || d < 1 || d > 31) return 0;
    *t = day_number(y, mo, d) * 86400L + h * 3600L + mi * 60L + se;
    return 1;
}

static int short_start(const char *log) {
    char line[512];
    long first = 0, last = 0, t;
    int have = 0;
    struct stat st;
    FILE *f;
    if (stat(log, &st) != 0 || st.st_size == 0 || st.st_size > TAXI_LOG_MAX_BYTES / 2) return 0;
    f = fopen(log, "r");
    if (!f) return 0;
    while (fgets(line, sizeof line, f)) {
        if (!line_time(line, &t)) continue;
        if (!have) first = t;
        last = t;
        have = 1;
    }
    fclose(f);
    return have && last >= first && last - first < TAXI_LOG_SHORT_S;
}

int taxi_log_open(taxi_log *l, const char *dir) {
    char from[256], to[256], logs[224];
    int i;
    FILE *f;
    memset(l, 0, sizeof *l);
    fmt(l->dir, sizeof l->dir, "%s", dir);
    fmt(logs, sizeof logs, "%s/logs", dir);
    fmt(l->log, sizeof l->log, "%s/taxi.log", logs);
    make_dir(dir);
    make_dir(logs);
    for (i = TAXI_LOG_KEEP; i < TAXI_LOG_KEPT_BEFORE; ++i) {   /* v1.8.1 keeps 3 starts, older versions kept 5 */
        fmt(to, sizeof to, "%s.%d", l->log, i);
        unlink(to);
    }
    if (short_start(l->log)) {
        f = fopen(l->log, "a");
        if (!f) return 0;
        fputs("--- next start (the start above ran under 2 minutes: kept in the same file) ---\n", f);
        fclose(f);
        l->ready = 1;
        return 1;
    }
    fmt(to, sizeof to, "%s.%d", l->log, TAXI_LOG_KEEP - 1);
    unlink(to);
    for (i = TAXI_LOG_KEEP - 2; i >= 0; --i) {
        if (i == 0) fmt(from, sizeof from, "%s", l->log);
        else fmt(from, sizeof from, "%s.%d", l->log, i);
        fmt(to, sizeof to, "%s.%d", l->log, i + 1);
        rename(from, to);                     /* a missing one is fine */
    }
    f = fopen(l->log, "w");
    if (!f) return 0;
    fclose(f);
    l->ready = 1;
    return 1;
}

void taxi_log_line(taxi_log *l, const char *level, const char *text) {
    char when[32] = "?";
    struct stat st;
    FILE *f;
    time_t now;
    struct tm tmv;
    if (!l->ready || l->full) return;
    if (stat(l->log, &st) == 0 && st.st_size >= TAXI_LOG_MAX_BYTES) {
        f = fopen(l->log, "a");
        if (f) { fputs("... log full: later lines dropped until the next start\n", f); fclose(f); }
        l->full = 1;
        return;
    }
    now = time(0);
    if (taxi_kst(now, &tmv)) strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &tmv);
    f = fopen(l->log, "a");
    if (!f) return;
    fprintf(f, "%s %s %s\n", when, level, text);
    fclose(f);
}

static void pref_path(const taxi_log *l, const char *name, char *out, unsigned size) {
    fmt(out, size, "%s/%s", l->dir, name);
}

int taxi_pref_get(const taxi_log *l, const char *name) {
    char p[256];
    pref_path(l, name, p, sizeof p);
    return access(p, F_OK) == 0;
}

int taxi_pref_set(const taxi_log *l, const char *name, int on) {
    char p[256];
    pref_path(l, name, p, sizeof p);
    if (on) {
        FILE *f = fopen(p, "w");
        if (!f) return 0;
        fputs("1\n", f);
        return fclose(f) == 0;
    }
    return unlink(p) == 0 || errno == ENOENT;
}

int taxi_data_write(const taxi_log *l, const char *name, const char *text) {
    char p[256], tmp[264];
    size_t n = strlen(text);
    int ok = 1, fd;
    FILE *f;
    pref_path(l, name, p, sizeof p);
    fmt(tmp, sizeof tmp, "%s.tmp", p);
    f = fopen(tmp, "w");
    if (!f) return 0;
    if (fwrite(text, 1, n, f) != n) ok = 0;
    if (fflush(f) != 0) ok = 0;
    fd = fileno(f);
    if (fd < 0 || fsync(fd) != 0) ok = 0;   /* the head unit may lose power right after */
    if (fclose(f) != 0) ok = 0;
    if (ok && rename(tmp, p) != 0) ok = 0;
    if (!ok) unlink(tmp);
    return ok;
}

int taxi_data_read(const taxi_log *l, const char *name, char *buf, unsigned size) {
    char p[256];
    size_t n;
    FILE *f;
    if (!size) return -1;
    pref_path(l, name, p, sizeof p);
    f = fopen(p, "r");
    if (!f) return -1;
    n = fread(buf, 1, size, f);
    fclose(f);
    if (n >= size) return -1;            /* larger than any file this version writes */
    buf[n] = 0;
    return (int)n;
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
    if (fd >= 0) fsync(fd);              /* the stick may be pulled right after the tick */
    if (fclose(out) != 0) ok = 0;
    if (!ok) unlink(to);
    return ok;
}

/* v1.8.1 (the owner, 2026-12-21: every copy made all the logs again under a new name, so the stick filled with the same logs):
 * how a log compares with a file already in the stick's log folder.
 * 1: the same bytes; 2: the stick's file is a shorter start of the log (the same log, copied while it was still being written). */
static int compare_copy(const char *log, const char *copy) {
    char a[2048], b[2048];
    size_t na, nb;
    int r = 1;
    FILE *fa = fopen(log, "rb"), *fb;
    if (!fa) return 0;
    fb = fopen(copy, "rb");
    if (!fb) { fclose(fa); return 0; }
    for (;;) {
        na = fread(a, 1, sizeof a, fa);
        nb = fread(b, 1, sizeof b, fb);
        if (memcmp(a, b, na < nb ? na : nb) != 0) { r = 0; break; }
        if (na == nb) { if (na == 0) break; continue; }
        if (nb < na && fread(b, 1, 1, fb) == 0) r = 2;   /* the copy ended first: it is a start of the log */
        else r = 0;
        break;
    }
    if (r == 2 && (ferror(fa) || ferror(fb))) r = 0;
    fclose(fa);
    fclose(fb);
    return r;
}

/* Looks through folder's taxi_*.log files for log. Returns 1 when one holds the same bytes, 2 when one is a shorter start of it
 * (its path in older, to be replaced by the new copy), else 0. */
static int find_copy(const char *folder, const char *log, char *older, unsigned older_size) {
    DIR *d = opendir(folder);
    struct dirent *e;
    struct stat ls, cs;
    int found = 0;
    if (older_size) older[0] = 0;
    if (!d) return 0;
    if (stat(log, &ls) != 0) { closedir(d); return 0; }
    while ((e = readdir(d)) != 0) {
        char p[320];
        size_t n = strlen(e->d_name);
        int r;
        if (strncmp(e->d_name, "taxi_", 5) || n < 5 || strcmp(e->d_name + n - 4, ".log")) continue;
        fmt(p, sizeof p, "%s/%s", folder, e->d_name);
        if (stat(p, &cs) != 0 || !S_ISREG(cs.st_mode) || cs.st_size > ls.st_size) continue;
        if (cs.st_size == 0 && ls.st_size != 0) continue;
        r = compare_copy(log, p);
        if (r == 1) { found = 1; break; }
        if (r == 2 && !found) { found = 2; fmt(older, older_size, "%s", p); }
    }
    closedir(d);
    return found;
}

/* Copies log to to unless the folder holds it already (++*same). A shorter copy of the same log is removed once the new copy is
 * written. Returns 1 when a file was written. */
static int copy_new(const char *folder, const char *log, const char *to, int *same) {
    char older[320];
    int r;
    if (access(log, R_OK) != 0) return 0;
    r = find_copy(folder, log, older, sizeof older);
    if (r == 1) { ++*same; return 0; }
    if (!copy_file(log, to)) return 0;
    if (r == 2 && strcmp(older, to)) unlink(older);
    return 1;
}

/* Writable stick folder: a test file can be made and removed. */
int taxi_usb_writable(const char *mount) {
    char t[256];
    int fd;
    fmt(t, sizeof t, "%s/.taxi_test", mount);
    fd = open(t, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return 0;
    close(fd);
    unlink(t);
    return 1;
}

/* Fills mounts with "<root>/<prefix><digit><alnum...>" folders, sorted by name for a stable choice. */
int taxi_usb_mounts(const char *const *roots, char mounts[][128], int max) {
    static const char *const defaults[] = {"/fs:usb", "/mnt:umass", 0};
    int n = 0, i, j;
    if (!roots) roots = defaults;
    for (i = 0; roots[i]; ++i) {
        char root[96], prefix[32];
        const char *colon = strchr(roots[i], ':');
        DIR *d;
        struct dirent *e;
        size_t len;
        if (!colon || (size_t)(colon - roots[i]) >= sizeof root) continue;
        memcpy(root, roots[i], (size_t)(colon - roots[i]));
        root[colon - roots[i]] = 0;
        fmt(prefix, sizeof prefix, "%s", colon + 1);
        len = strlen(prefix);
        d = opendir(root);
        if (!d) continue;
        while ((e = readdir(d)) != 0 && n < max) {
            const char *end;
            struct stat st;
            if (strncmp(e->d_name, prefix, len) || !isdigit((unsigned char)e->d_name[len])) continue;
            for (end = e->d_name + len; isalnum((unsigned char)*end); ++end) {}
            if (*end) continue;
            fmt(mounts[n], 128, "%s/%s", root, e->d_name);
            if (stat(mounts[n], &st) == 0 && S_ISDIR(st.st_mode)) ++n;
        }
        closedir(d);
    }
    for (i = 1; i < n; ++i)                   /* insertion sort, n is tiny */
        for (j = i; j > 0 && strcmp(mounts[j - 1], mounts[j]) > 0; --j) {
            char t[128];
            memcpy(t, mounts[j], 128); memcpy(mounts[j], mounts[j - 1], 128); memcpy(mounts[j - 1], t, 128);
        }
    return n;
}

taxi_usb_result taxi_log_copy_usb(const taxi_log *l, const char *const *roots, const char *stamp, int *count,
                                  int *same, char *where, unsigned where_size) {
    char mounts[8][128], ts[16], from[256], to[256], dir[160];
    int n, m, i, copied = 0, any_log = 0, already = 0;
    *count = 0;
    if (same) *same = 0;
    if (where && where_size) where[0] = 0;
    if (stamp) fmt(ts, sizeof ts, "%s", stamp);
    else {
        time_t now = time(0);
        struct tm tmv;
        if (taxi_kst(now, &tmv)) strftime(ts, sizeof ts, "%m%d_%H%M", &tmv);
        else fmt(ts, sizeof ts, "0000_0000");
    }
    for (i = 0; i < TAXI_LOG_KEEP; ++i) {
        if (i == 0) fmt(from, sizeof from, "%s", l->log);
        else fmt(from, sizeof from, "%s.%d", l->log, i);
        if (access(from, R_OK) == 0) any_log = 1;
    }
    if (!any_log) return TAXI_USB_NO_LOGS;
    n = taxi_usb_mounts(roots, mounts, 8);
    if (n == 0) return TAXI_USB_NO_STICK;
    for (m = 0; m < n; ++m) {
        if (!taxi_usb_writable(mounts[m])) continue;
        /* v1.6.2: into "Taxi Meter Log" at the top of the stick (made when missing; the stick's top if it cannot be) */
        fmt(dir, sizeof dir, "%s/" TAXI_USB_LOG_DIR, mounts[m]);
        if (mkdir(dir, 0777) != 0 && errno != EEXIST) fmt(dir, sizeof dir, "%s", mounts[m]);
        for (i = 0; i < TAXI_LOG_KEEP; ++i) {
            if (i == 0) {
                fmt(from, sizeof from, "%s", l->log);
                fmt(to, sizeof to, "%s/taxi_%s_now.log", dir, ts);
            } else {
                fmt(from, sizeof from, "%s.%d", l->log, i);
                fmt(to, sizeof to, "%s/taxi_%s_prev%d.log", dir, ts, i);
            }
            if (copy_new(dir, from, to, &already)) ++copied;
        }
        for (i = 0; i < 2; ++i) {             /* the worker's driving-mode probe log, when it ran */
            fmt(from, sizeof from, i ? "%s/logs/probe.log.1" : "%s/logs/probe.log", l->dir);
            fmt(to, sizeof to, i ? "%s/taxi_%s_probe_prev.log" : "%s/taxi_%s_probe.log", dir, ts);
            if (copy_new(dir, from, to, &already)) ++copied;
        }
        if (where && where_size) fmt(where, where_size, "%s", dir);
        *count = copied;
        if (same) *same = already;
        return TAXI_USB_OK;                   /* the first writable stick is enough */
    }
    return TAXI_USB_READ_ONLY;
}
