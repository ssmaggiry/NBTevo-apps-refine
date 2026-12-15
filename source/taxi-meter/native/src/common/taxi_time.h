#ifndef TAXI_TIME_H
#define TAXI_TIME_H
/* v1.7.0: log times in Korean time. The car's head unit keeps UTC (the v1.6.2 logs said 14:10 at 23:10 KST), so
 * the clock is shifted by 9 h by hand instead of trusting localtime(). Korea has no daylight saving time. */
#include <time.h>

#define TAXI_KST_OFFSET_S (9 * 3600)

static inline struct tm *taxi_kst(time_t t, struct tm *out) {
    const time_t shifted = t + TAXI_KST_OFFSET_S;
    return gmtime_r(&shifted, out);
}

#endif
