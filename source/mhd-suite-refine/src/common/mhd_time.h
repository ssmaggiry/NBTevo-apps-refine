#ifndef MHD_TIME_H
#define MHD_TIME_H
/* v1.5.6: log times in Korean time. The car's head unit keeps UTC (the v1.5.4 log said 11:12 at 20:12 KST), so the
 * clock is shifted by 9 h by hand instead of trusting localtime(). Korea has no daylight saving time. */
#include <time.h>

#define MHD_KST_OFFSET_S (9 * 3600)

static inline struct tm *mhd_kst(time_t t, struct tm *out) {
    const time_t shifted = t + MHD_KST_OFFSET_S;
    return gmtime_r(&shifted, out);
}

#endif
