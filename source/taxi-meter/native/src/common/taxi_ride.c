/* v1.8.0: the saved ride as text (taxi_ride_format / taxi_ride_parse, declared in taxi_meter.h). Kept out of
 * taxi_meter.c, which also builds without a C library (tools/make_preview.py compiles it to WebAssembly). */
#include "taxi_meter.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int finite_number(double v) { return v == v && v - v == 0.0; }

/* v1.8.0: saved ride. One "key value" per line after a "taxi-ride 1" header; unknown keys are skipped so a later
 * version can add some. Every key below has to be present and sane, otherwise nothing is restored, but for those after
 * K_NEED (v1.9.0). "night" was the 20 % button until v1.8.7: read as 심야, written as 0 for a version gone back to. */
#define TAXI_RIDE_LIMIT 1.0e7     /* 10,000 km / 115 days: far above anything a ride reaches */
int taxi_ride_format(const taxi_meter *m, char *buf, unsigned size) {
    int n = snprintf(buf, size,
                     "taxi-ride 1\nfare %d\ndist_m %.3f\ndrive_s %.3f\nlow_s %.3f\nbase %.6f\nunit %.6f\n"
                     "night 0\nlate %d\nout %d\nsport %d\ndiscount %d\nhome %d\n",
                     m->fare_won, m->dist_m, m->drive_s, m->low_s, m->base_progress, m->unit_progress,
                     m->late ? 1 : 0, m->out ? 1 : 0, m->sport ? 1 : 0, m->discount ? 1 : 0, m->home);
    return (n < 0 || (unsigned)n >= size) ? -1 : n;
}

int taxi_ride_parse(taxi_meter *m, const char *text) {
    enum { K_FARE, K_DIST, K_DRIVE, K_LOW, K_BASE, K_UNIT, K_NIGHT, K_LATE, K_OUT, K_SPORT, K_NEED,
           K_DISCOUNT = K_NEED, K_HOME, K_COUNT };
    static const char *const keys[K_COUNT] = {"fare", "dist_m", "drive_s", "low_s", "base", "unit",
                                              "night", "late", "out", "sport", "discount", "home"};
    double v[K_COUNT] = {0};
    int have = 0, k, first = 1;
    taxi_meter r;
    const char *p = text;
    if (!text) return 0;
    while (*p) {
        char line[96], key[24];
        const char *eol = strchr(p, '\n');
        size_t len = eol ? (size_t)(eol - p) : strlen(p);
        double val;
        char *end;
        if (len >= sizeof line) return 0;
        memcpy(line, p, len); line[len] = 0;
        p += len + (eol ? 1 : 0);
        if (len && line[len - 1] == '\r') line[--len] = 0;
        if (first) { if (strcmp(line, "taxi-ride 1")) return 0; first = 0; continue; }
        if (!len) continue;
        if (sscanf(line, "%23s", key) != 1) return 0;
        val = strtod(line + strlen(key), &end);
        if (end == line + strlen(key) || !finite_number(val)) return 0;
        while (*end == ' ' || *end == '\t') ++end;
        if (*end) return 0;
        for (k = 0; k < K_COUNT; ++k)
            if (!strcmp(key, keys[k])) { v[k] = val; have |= 1 << k; }
    }
    if (first || (have & ((1 << K_NEED) - 1)) != (1 << K_NEED) - 1) return 0;
    if (v[K_FARE] < TAXI_BASE_FARE_WON || v[K_FARE] > TAXI_FARE_MAX_WON || v[K_FARE] != floor(v[K_FARE]) ||
        (int)v[K_FARE] % TAXI_UNIT_WON != 0) return 0;
    for (k = K_DIST; k <= K_LOW; ++k) if (v[k] < 0.0 || v[k] > TAXI_RIDE_LIMIT) return 0;
    if (v[K_BASE] < 0.0 || v[K_BASE] > 1.0 || v[K_UNIT] < 0.0 || v[K_UNIT] >= 1.0) return 0;
    for (k = K_NIGHT; k <= K_DISCOUNT; ++k) if (v[k] != 0.0 && v[k] != 1.0) return 0;
    if (v[K_NIGHT] != 0.0 && v[K_LATE] != 0.0) return 0;
    if (v[K_HOME] < 0.0 || v[K_HOME] > 99999.0 || v[K_HOME] != floor(v[K_HOME])) return 0;

    r = *m;
    taxi_reset_ride(&r);
    r.running = 0;                      /* back as an ended ride: the driver decides when it goes on */
    r.fare_won = (int)v[K_FARE];
    r.dist_m = v[K_DIST]; r.drive_s = v[K_DRIVE]; r.low_s = v[K_LOW];
    r.base_progress = v[K_BASE]; r.unit_progress = v[K_UNIT];
    r.late = v[K_NIGHT] != 0.0 || v[K_LATE] != 0.0; r.out = v[K_OUT] != 0.0;
    r.discount = v[K_DISCOUNT] != 0.0; r.home = (int)v[K_HOME];
    r.sport = v[K_SPORT] != 0.0;         /* set directly: no transform effect on start-up */
    r.fx_active = 0; r.fx_elapsed_s = 0.0; r.fx_stage = r.sport ? TAXI_FX_STAGES - 1 : 0;
    *m = r;
    return 1;
}

void taxi_ride_forget_sport(taxi_meter *m) {
    m->sport = 0;
    m->fx_active = 0; m->fx_elapsed_s = 0.0; m->fx_stage = 0;
}
