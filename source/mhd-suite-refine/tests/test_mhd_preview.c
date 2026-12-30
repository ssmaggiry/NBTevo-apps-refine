/* The menu's preview picture returns 0.7 s after the app went out of sight, and never under an open page. */
#include "mhd_preview.h"
#include <stdio.h>
static int bad;
#define CHECK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
int main(void) {
    {   /* to another app */
        mhd_preview p = {0, 0, 0};
        CHECK(!mhd_preview_sight(&p, 0, 1, 1000));
        mhd_preview_open(&p);
        CHECK(mhd_preview_sight(&p, 0, 0, 5000));
        CHECK(!mhd_preview_due(&p, 5400) && mhd_preview_due(&p, 5700) && !mhd_preview_due(&p, 6000));
    }
    {   /* back within 0.7 s: opened again, or only the menu's preview */
        mhd_preview p = {1, 0, 0};
        CHECK(mhd_preview_sight(&p, 0, 0, 5000) && !mhd_preview_sight(&p, 0, 1, 5200));
        mhd_preview_open(&p);
        CHECK(!mhd_preview_due(&p, 5700));
        CHECK(mhd_preview_sight(&p, 0, 0, 7000) && !mhd_preview_sight(&p, 0, 1, 7200) && mhd_preview_due(&p, 7700));
    }
    {   /* into the settings and back, in both orders of the two events */
        mhd_preview p = {1, 0, 0};
        CHECK(mhd_preview_sight(&p, 0, 0, 1000) && !mhd_preview_sight(&p, 1, 1, 1010) && !mhd_preview_due(&p, 1700));
        CHECK(mhd_preview_sight(&p, 1, 0, 9000) && !mhd_preview_sight(&p, 0, 1, 9010));
        mhd_preview_open(&p);
        CHECK(!mhd_preview_due(&p, 9700));
        CHECK(!mhd_preview_sight(&p, 2, 1, 10000) && !mhd_preview_sight(&p, 0, 0, 10010) && !mhd_preview_due(&p, 10700));
        CHECK(mhd_preview_sight(&p, 2, 0, 20000) && mhd_preview_due(&p, 20700));    /* from there to another app */
    }
    {   /* OPTIONS previews the settings beside the open page: the tiles stay */
        mhd_preview p = {1, 0, 0};
        CHECK(!mhd_preview_sight(&p, 1, 1, 1000) && !mhd_preview_sight(&p, 1, 0, 2000) && !mhd_preview_due(&p, 2700));
    }
    {   /* out twice: the first timer is too early; the clock's end; a timer 50 ms early */
        mhd_preview p = {1, 0, 0};
        CHECK(mhd_preview_sight(&p, 0, 0, 1000) && !mhd_preview_sight(&p, 0, 1, 1200) && mhd_preview_sight(&p, 0, 0, 1500));
        CHECK(!mhd_preview_due(&p, 1700) && mhd_preview_due(&p, 2200));
        CHECK(mhd_preview_sight(&p, 0, 0, 0xffffff00u) && mhd_preview_due(&p, 0xffffff00u + 660u));
    }
    if (!bad) printf("preview picture: ok\n");
    return bad;
}
