/* The logging mode's file: there = on, gone = off, also when asked twice or when it cannot be written. */
#include "mhd_logging.h"
#include <stdio.h>
#include <stdlib.h>
static int bad;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
int main(void) {
    char dir[] = "/tmp/mhd-logging-XXXXXX", path[64], none[64];
    if (!mkdtemp(dir)) return 1;
    snprintf(path, sizeof path, "%s/mhd_logging_mode", dir);
    snprintf(none, sizeof none, "%s/none/mhd_logging_mode", dir);
    CHECK(!mhd_logging_on(path) && mhd_logging_set(path, 0) == 0);
    CHECK(mhd_logging_set(path, 1) == 0 && mhd_logging_on(path) && mhd_logging_set(path, 1) == 0 && mhd_logging_on(path));
    CHECK(mhd_logging_set(path, 0) == 0 && !mhd_logging_on(path));
    CHECK(mhd_logging_set(none, 1) != 0 && !mhd_logging_on(none));
    CHECK(rmdir(dir) == 0);
    if (!bad) printf("logging mode file: ok\n");
    return bad;
}
