/* Host tests for mhd_log.c: 5-start rotation, size cap, the checkbox flag, and the USB copy. */
#define _POSIX_C_SOURCE 200809L
#include "mhd_log.h"
#include "mhd_time.h"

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
    int i, count, same;
    if (!mkdtemp(base)) return 2;
    {   /* v1.5.6: Korean time, whatever the clock's zone: 2026-12-24 15:30 UTC is 00:30 the next day */
        struct tm k;
        CHECK(mhd_kst((time_t)1798126200, &k) && k.tm_mday == 25 && k.tm_hour == 0 && k.tm_min == 30);
    }
    snprintf(dir, sizeof dir, "%s/data", base);

    /* rotation: start 7 times, each start writes its number; only the last 3 starts are kept */
    /* (each start spans 10 minutes: written by hand with fixed times, a start under 2 minutes is not shifted, see below) */
    mkdir(dir, 0755);                                             /* .3 and .4 left by a version that kept five */
    snprintf(p, sizeof p, "%s/logs", dir); mkdir(p, 0755);
    for (i = 3; i <= 4; ++i) {
        FILE *g;
        snprintf(p, sizeof p, "%s/logs/mhd.log.%d", dir, i);
        g = fopen(p, "w");
        if (g) { fputs("old\n", g); fclose(g); }
        CHECK(exists(p));
    }
    for (i = 1; i <= 7; ++i) {
        FILE *g;
        CHECK(mhd_log_open(&l, dir) == 1);
        g = fopen(l.log, "a");
        CHECK(g != 0);
        if (g) { fprintf(g, "2026-12-21 10:00:00 INFO start %d\n2026-12-21 10:10:00 INFO drive\n", i); fclose(g); }
    }
    snprintf(p, sizeof p, "%s/logs/mhd.log", dir);   CHECK(contains(p, "INFO start 7"));
    snprintf(p, sizeof p, "%s/logs/mhd.log.1", dir); CHECK(contains(p, "start 6"));
    snprintf(p, sizeof p, "%s/logs/mhd.log.2", dir); CHECK(contains(p, "start 5"));
    snprintf(p, sizeof p, "%s/logs/mhd.log.3", dir); CHECK(!exists(p));
    snprintf(p, sizeof p, "%s/logs/mhd.log.4", dir); CHECK(!exists(p));

    /* short starts (iDrive restarts right after a start): no shift, the next start goes on in the same file */
    {
        FILE *g;
        CHECK(mhd_log_open(&l, dir) == 1);                          /* start 7 spanned 10 minutes: shifted */
        snprintf(p, sizeof p, "%s/logs/mhd.log.1", dir); CHECK(contains(p, "start 7"));
        g = fopen(l.log, "a");
        if (g) { fputs("2026-12-21 23:59:30 INFO start 8\n2026-12-22 00:00:20 INFO restart\n", g); fclose(g); }  /* 50 s */
        CHECK(mhd_log_open(&l, dir) == 1);
        mhd_log_line(&l, "INFO", "start 9");
        snprintf(p, sizeof p, "%s/logs/mhd.log", dir);
        CHECK(contains(p, "start 8") && contains(p, "--- next start") && contains(p, "start 9"));
        snprintf(p, sizeof p, "%s/logs/mhd.log.1", dir); CHECK(contains(p, "start 7"));   /* the drive stays in place */
        snprintf(p, sizeof p, "%s/logs/mhd.log.2", dir); CHECK(contains(p, "start 6"));
        g = fopen(l.log, "a");
        if (g) { fputs("2026-12-22 00:40:00 INFO a long drive after\n", g); fclose(g); }  /* now 40 min: shifted */
        CHECK(mhd_log_open(&l, dir) == 1);
        snprintf(p, sizeof p, "%s/logs/mhd.log.1", dir); CHECK(contains(p, "start 9"));
        snprintf(p, sizeof p, "%s/logs/mhd.log.2", dir); CHECK(contains(p, "start 7"));
        /* no readable times (the clock not set): shifted as before */
        g = fopen(l.log, "a");
        if (g) { fputs("? INFO no clock\n", g); fclose(g); }
        CHECK(mhd_log_open(&l, dir) == 1);
        snprintf(p, sizeof p, "%s/logs/mhd.log.1", dir); CHECK(contains(p, "no clock"));
    }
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
    CHECK(mhd_log_copy_usb(&l, roots, "1208_1550", &count, &same, where, sizeof where) == MHD_USB_NO_STICK);
    snprintf(p, sizeof p, "%s/fs", base); mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/fs/usbstick", base); mkdir(p, 0755);       /* no digit after the prefix: not a stick */
    snprintf(p, sizeof p, "%s/mnt", base); mkdir(p, 0755);
    snprintf(p, sizeof p, "%s/mnt/umass0", base); mkdir(p, 0555);       /* read-only */
    if (geteuid() != 0) {   /* root can write anywhere; the read-only case is only meaningful otherwise */
        CHECK(mhd_log_copy_usb(&l, roots, "1208_1550", &count, &same, where, sizeof where) == MHD_USB_READ_ONLY);
    }
    snprintf(p, sizeof p, "%s/mnt/umass1t12", base); mkdir(p, 0755);
    CHECK(mhd_log_copy_usb(&l, roots, "1208_1550", &count, &same, where, sizeof where) == MHD_USB_OK);
    CHECK(count == 3);
    /* as root the "read-only" umass0 is writable too, and it sorts first */
    CHECK(strstr(where, geteuid() == 0 ? "/mnt/umass0/logs/MHD Suite Refine Log" : "/mnt/umass1t12/logs/MHD Suite Refine Log") != 0);
    snprintf(p, sizeof p, "%s/mhd_1208_1550_now.log", where);   CHECK(exists(p));
    snprintf(p, sizeof p, "%s/mhd_1208_1550_prev2.log", where); CHECK(contains(p, "start 9"));
    snprintf(p, sizeof p, "%s/.mhd_test", where);              CHECK(!exists(p));

    /* the same logs again: nothing new is copied; a log that grew replaces its shorter copy */
    CHECK(mhd_log_copy_usb(&l, roots, "1208_1552", &count, &same, where, sizeof where) == MHD_USB_OK);
    CHECK(count == 0 && same == 3);
    snprintf(p, sizeof p, "%s/mhd_1208_1552_now.log", where);   CHECK(!exists(p));
    {   /* the log is full by now (size cap above): the line is added by hand */
        FILE *g = fopen(l.log, "a");
        CHECK(g != 0);
        if (g) { fputs("grown after the copy\n", g); fclose(g); }
    }
    CHECK(mhd_log_copy_usb(&l, roots, "1208_1553", &count, &same, where, sizeof where) == MHD_USB_OK);
    CHECK(count == 1 && same == 2);
    snprintf(p, sizeof p, "%s/mhd_1208_1553_now.log", where);   CHECK(size_of(p) == size_of(l.log));
    snprintf(p, sizeof p, "%s/mhd_1208_1550_now.log", where);   CHECK(!exists(p));   /* the shorter copy went */
    snprintf(p, sizeof p, "%s/mhd_1208_1550_prev1.log", where); CHECK(exists(p));    /* other logs stay */

    /* no logs at all */
    {
        mhd_log empty;
        memset(&empty, 0, sizeof empty);
        snprintf(empty.log, sizeof empty.log, "%s/nowhere/mhd.log", base);
        CHECK(mhd_log_copy_usb(&empty, roots, 0, &count, &same, where, sizeof where) == MHD_USB_NO_LOGS);
    }

    snprintf(p, sizeof p, "rm -rf '%s'", base);
    if (system(p) != 0) fprintf(stderr, "cleanup failed: %s\n", base);
    if (failures) { fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    puts("test_mhd_log: OK");
    return 0;
}
