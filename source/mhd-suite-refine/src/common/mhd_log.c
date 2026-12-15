#ifndef __QNX__
#define _POSIX_C_SOURCE 200809L   /* host builds; QNX headers expose these by default */
#endif
#include "mhd_log.h"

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

int mhd_log_open(mhd_log *l, const char *dir) {
    char from[256], to[256], logs[224];
    int i;
    FILE *f;
    memset(l, 0, sizeof *l);
    fmt(l->dir, sizeof l->dir, "%s", dir);
    fmt(logs, sizeof logs, "%s/logs", dir);
    fmt(l->log, sizeof l->log, "%s/mhd.log", logs);
    make_dir(dir);
    make_dir(logs);
    fmt(to, sizeof to, "%s.%d", l->log, MHD_LOG_KEEP - 1);
    unlink(to);
    for (i = MHD_LOG_KEEP - 2; i >= 0; --i) {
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

void mhd_log_line(mhd_log *l, const char *level, const char *text) {
    char when[32] = "?";
    struct stat st;
    FILE *f;
    time_t now;
    struct tm tmv;
    if (!l->ready || l->full) return;
    if (stat(l->log, &st) == 0 && st.st_size >= MHD_LOG_MAX_BYTES) {
        f = fopen(l->log, "a");
        if (f) { fputs("... log full: later lines dropped until the next start\n", f); fclose(f); }
        l->full = 1;
        return;
    }
    now = time(0);
    if (localtime_r(&now, &tmv)) strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &tmv);
    f = fopen(l->log, "a");
    if (!f) return;
    fprintf(f, "%s %s %s\n", when, level, text);
    fclose(f);
}

static void pref_path(const mhd_log *l, const char *name, char *out, unsigned size) {
    fmt(out, size, "%s/%s", l->dir, name);
}

int mhd_pref_get(const mhd_log *l, const char *name) {
    char p[256];
    pref_path(l, name, p, sizeof p);
    return access(p, F_OK) == 0;
}

int mhd_pref_set(const mhd_log *l, const char *name, int on) {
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

/* Writable stick folder: a test file can be made and removed. */
int mhd_usb_writable(const char *mount) {
    char t[256];
    int fd;
    fmt(t, sizeof t, "%s/.mhd_test", mount);
    fd = open(t, O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (fd < 0) return 0;
    close(fd);
    unlink(t);
    return 1;
}

/* Fills mounts with "<root>/<prefix><digit><alnum...>" folders, sorted by name for a stable choice. */
int mhd_usb_mounts(const char *const *roots, char mounts[][128], int max) {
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

mhd_usb_result mhd_log_copy_usb(const mhd_log *l, const char *const *roots, const char *stamp, int *count,
                                  char *where, unsigned where_size) {
    char mounts[8][128], ts[16], from[256], to[256];
    int n, m, i, copied = 0, any_log = 0;
    *count = 0;
    if (where && where_size) where[0] = 0;
    if (stamp) fmt(ts, sizeof ts, "%s", stamp);
    else {
        time_t now = time(0);
        struct tm tmv;
        if (localtime_r(&now, &tmv)) strftime(ts, sizeof ts, "%m%d_%H%M", &tmv);
        else fmt(ts, sizeof ts, "0000_0000");
    }
    for (i = 0; i < MHD_LOG_KEEP; ++i) {
        if (i == 0) fmt(from, sizeof from, "%s", l->log);
        else fmt(from, sizeof from, "%s.%d", l->log, i);
        if (access(from, R_OK) == 0) any_log = 1;
    }
    if (!any_log) return MHD_USB_NO_LOGS;
    n = mhd_usb_mounts(roots, mounts, 8);
    if (n == 0) return MHD_USB_NO_STICK;
    for (m = 0; m < n; ++m) {
        char folder[200];
        if (!mhd_usb_writable(mounts[m])) continue;
        /* v1.5.1: everything goes into one folder on the stick */
        fmt(folder, sizeof folder, "%s/" MHD_USB_LOG_FOLDER, mounts[m]);
        if (mkdir(folder, 0755) != 0 && errno != EEXIST) continue;
        for (i = 0; i < MHD_LOG_KEEP; ++i) {
            if (i == 0) {
                fmt(from, sizeof from, "%s", l->log);
                fmt(to, sizeof to, "%s/mhd_%s_now.log", folder, ts);
            } else {
                fmt(from, sizeof from, "%s.%d", l->log, i);
                fmt(to, sizeof to, "%s/mhd_%s_prev%d.log", folder, ts, i);
            }
            if (access(from, R_OK) == 0 && copy_file(from, to)) ++copied;
        }
        if (where && where_size) fmt(where, where_size, "%s", folder);
        *count = copied;
        return MHD_USB_OK;                   /* the first writable stick is enough */
    }
    return MHD_USB_READ_ONLY;
}
