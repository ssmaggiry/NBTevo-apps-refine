/* Host tests for mhd_log.c: 5-start rotation, size cap, the checkbox flag, and the USB copy. */
#define _POSIX_C_SOURCE 200809L
#include "mhd_log.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static int exists(const char *p) { return access(p, F_OK) == 0; }
static long size_of(const char *p) { struct stat st; return stat(p, &st) == 0 ? (long)st.st_size : -1; }
static int contains(const char *p, const char *needle) {
    char buf[8192]; size_t n; FILE *f = fopen(p, "r");
    if (!f) return 0;
    n = fread(buf, 1, sizeof buf - 1, f); fclose(f); buf[n] = 0;
    return strstr(buf, needle) != 0;
}

int main(void) {
    char base[] = "/tmp/mhdlogXXXXXX", dir[256], p[512], where[128];
    const char *roots[3];
    char r1[300], r2[300];
    mhd_log l;
    int i, count;
    if (!mkdtemp(base)) return 2;
    snprintf(dir, sizeof dir, "%s/data", base);

    /* rotation: start 7 times, each start writes its number; only the last 5 starts are kept */
    for (i = 1; i <= 7; ++i) {
        char text[32];
        CHECK(mhd_log_open(&l, dir) == 1);
        snprintf(text, sizeof text, "start %d", i);
        mhd_log_line(&l, "INFO", text);
    }
    snprintf(p, sizeof p, "%s/logs/mhd.log", dir);   CHECK(contains(p, "INFO start 7"));
    snprintf(p, sizeof p, "%s/logs/mhd.log.1", dir); CHECK(contains(p, "start 6"));
    snprintf(p, sizeof p, "%s/logs/mhd.log.4", dir); CHECK(contains(p, "start 3"));
    snprintf(p, sizeof p, "%s/logs/mhd.log.5", dir); CHECK(!exists(p));

    /* size cap: one note, then nothing more */
    for (i = 0; i < 4000; ++i) mhd_log_line(&l, "ERROR", "a line that repeats to fill the log up to its cap");
    snprintf(p, sizeof p, "%s/logs/mhd.log", dir);
    CHECK(size_of(p) < MHD_LOG_MAX_BYTES + 200);
    CHECK(contains(p, "log full") || size_of(p) > 8000);
    CHECK(l.full == 1);

    /* the checkbox flag */
    CHECK(mhd_pref_get(&l, "sport_link") == 0);
    CHECK(mhd_pref_set(&l, "sport_link", 1) == 1);
    CHECK(mhd_pref_get(&l, "sport_link") == 1);
    CHECK(mhd_pref_set(&l, "sport_link", 0) == 1);
    CHECK(mhd_pref_get(&l, "sport_link") == 0);
    CHECK(mhd_pref_set(&l, "sport_link", 0) == 1);   /* unchecking twice is fine */

    /* USB: no stick, then a read-only one, then a writable one (the first writable stick is used) */
    snprintf(r1, sizeof r1, "%s/fs:usb", base);
    snprintf(r2, sizeof r2, "%s/mnt:umass", base);
    roots[0] = r1; roots[1] = r2; roots[2] = 0;
    CHECK(mhd_log_copy_usb(&l, roots, "1208_1550", &count, where, sizeof where) == MHD_USB_NO_STICK);
    snprintf(p, sizeof p, "%s/fs", base); mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/fs/usbstick", base); mkdir(p, 0755);       /* no digit after the prefix: not a stick */
    snprintf(p, sizeof p, "%s/mnt", base); mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/mnt/umass0", base); mkdir(p, 0555);       /* read-only */
    if (geteuid() != 0) {   /* root can write anywhere; the read-only case is only meaningful otherwise */
        CHECK(mhd_log_copy_usb(&l, roots, "1208_1550", &count, where, sizeof where) == MHD_USB_READ_ONLY);
    }
    snprintf(p, sizeof p, "%s/mnt/umass1t12", base); mkdir(p, 0755);
    CHECK(mhd_log_copy_usb(&l, roots, "1208_1550", &count, where, sizeof where) == MHD_USB_OK);
    CHECK(count == 5);
    /* as root the "read-only" umass0 is writable too, and it sorts first */
    CHECK(strstr(where, geteuid() == 0 ? "/mnt/umass0/MHD Suite Refine Log" : "/mnt/umass1t12/MHD Suite Refine Log") != 0);
    snprintf(p, sizeof p, "%s/mhd_1208_1550_now.log", where);   CHECK(exists(p));
    snprintf(p, sizeof p, "%s/mhd_1208_1550_prev4.log", where); CHECK(contains(p, "start 3"));
    snprintf(p, sizeof p, "%s/.mhd_test", where);              CHECK(!exists(p));

    /* no logs at all */
    {
        mhd_log empty;
        memset(&empty, 0, sizeof empty);
        snprintf(empty.log, sizeof empty.log, "%s/nowhere/mhd.log", base);
        CHECK(mhd_log_copy_usb(&empty, roots, 0, &count, where, sizeof where) == MHD_USB_NO_LOGS);
    }

    snprintf(p, sizeof p, "rm -rf '%s'", base);
    if (system(p) != 0) fprintf(stderr, "cleanup failed: %s\n", base);
    if (failures) { fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    puts("test_mhd_log: OK");
    return 0;
}
