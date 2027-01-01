#include "taxi_meter.h"
#include "taxi_city.h"

#include <math.h>
#include <stdio.h>
#include <string.h>

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { \
    fprintf(stderr, "%s:%d: CHECK failed: %s\n", __FILE__, __LINE__, #cond); ++failures; } } while (0)

static void run(taxi_meter *m, double kmh, double seconds) {
    int i, n = (int)(seconds * 10.0 + 0.5);
    for (i = 0; i < n; ++i) taxi_tick(m, kmh, 0.1, 1);
}
static void snap(const taxi_meter *m, taxi_snapshot *s) { taxi_snapshot_build(m, s); }

static void test_base_fare_holds_for_1600_m(void) {
    taxi_meter m; taxi_init(&m);
    run(&m, 60, 99);                  /* about 1650 m */
    CHECK(m.fare_won == 4800);
    run(&m, 60, 5);                   /* past 1600 m + 131 m */
    CHECK(m.fare_won == 4900);
}

static void test_surcharge_skips_base_distance(void) {
    taxi_meter m; taxi_init(&m);
    taxi_action(&m, TAXI_ACT_SPORT);
    CHECK(fabs(taxi_multiplier(&m) - 1.5) < 1e-9);
    run(&m, 60, 53.0);                /* about 883 m at 87.3 m per 100 won */
    CHECK(m.fare_won == 5800);
}

static void test_multiplier_combinations(void) {
    taxi_meter m; taxi_init(&m);
    taxi_action(&m, TAXI_ACT_LATE); taxi_action(&m, TAXI_ACT_OUT); taxi_action(&m, TAXI_ACT_SPORT);
    CHECK(fabs(taxi_multiplier(&m) - 2.1) < 1e-9);
    m.late_pct = 20;
    CHECK(fabs(taxi_multiplier(&m) - 1.9) < 1e-9);
    taxi_action(&m, TAXI_ACT_RIDE); taxi_action(&m, TAXI_ACT_DISCOUNT);                /* what the ride costs is not touched */
    CHECK(m.discount && fabs(taxi_multiplier(&m) - 1.9) < 1e-9);
    CHECK(!taxi_action(&m, 46) && !taxi_action(&m, 0));
}

static void test_low_speed_time_fare(void) {
    taxi_meter m; taxi_init(&m);
    taxi_action(&m, TAXI_ACT_SPORT);
    run(&m, 10, 60);
    CHECK(fabs(m.low_s - 60.0) < 0.2);
    CHECK(m.fare_won == 5200);        /* 60 s + 167 m at x1.5 */
}

static void test_ride_button(void) {
    taxi_meter m; taxi_snapshot s;
    taxi_init(&m);
    run(&m, 60, 10);
    taxi_action(&m, TAXI_ACT_RIDE);
    CHECK(!m.running);
    snap(&m, &s);
    CHECK(s.image[5] == TAXI_IMG_BTN_RIDE_START);
    { double d = m.dist_m; run(&m, 60, 10); CHECK(m.dist_m == d); }
    {   /* v1.8.0: starting again goes on from the fare on screen */
        int fare = m.fare_won; double d = m.dist_m;
        taxi_action(&m, TAXI_ACT_RIDE);
        CHECK(m.running && m.dist_m == d && m.fare_won == fare);
    }
    snap(&m, &s);
    CHECK(s.image[5] == TAXI_IMG_BTN_RIDE_STOP && s.image[45] == TAXI_IMG_BTN_RESET_DIM);
}

static void test_reset_button(void) {
    taxi_meter m; taxi_snapshot s;
    taxi_init(&m);
    taxi_action(&m, TAXI_ACT_OUT);
    run(&m, 60, 200);
    CHECK(m.fare_won > 4800);
    CHECK(taxi_action(&m, TAXI_ACT_RESET));          /* during a ride: ignored */
    CHECK(m.running && m.fare_won > 4800 && m.dist_m > 0.0);
    taxi_action(&m, TAXI_ACT_RIDE);                  /* end the ride */
    snap(&m, &s);
    CHECK(s.image[45] == TAXI_IMG_BTN_RESET);
    taxi_action(&m, TAXI_ACT_RESET);
    CHECK(m.running && m.fare_won == 4800 && m.dist_m == 0.0 && m.drive_s == 0.0 && m.low_s == 0.0 &&
          m.unit_progress == 0.0 && m.base_progress == 0.0);
    CHECK(m.out);                                    /* the surcharge buttons stay as they are */
    run(&m, 60, 20);
    CHECK(m.running && m.fare_won == 5100 && m.dist_m > 330.0 && m.dist_m < 340.0);   /* 1.2x, no base distance */
}

static void test_ride_save_and_restore(void) {
    taxi_meter m, r; char text[TAXI_RIDE_TEXT_MAX], bad[TAXI_RIDE_TEXT_MAX]; int n;
    taxi_init(&m);
    taxi_action(&m, TAXI_ACT_LATE);
    taxi_action(&m, TAXI_ACT_SPORT);
    run(&m, 47, 600);
    run(&m, 0, 17);
    n = taxi_ride_format(&m, text, sizeof text);
    CHECK(n > 0 && n < (int)sizeof text);
    CHECK(taxi_ride_format(&m, text, 20) == -1);
    taxi_ride_format(&m, text, sizeof text);
    taxi_init(&r);
    CHECK(taxi_ride_parse(&r, text));
    CHECK(!r.running && r.fare_won == m.fare_won && r.late && !r.out && !r.discount && r.home == 0 && r.sport && !r.fx_active);
    CHECK(fabs(r.dist_m - m.dist_m) < 0.001 && fabs(r.drive_s - m.drive_s) < 0.001 && fabs(r.low_s - m.low_s) < 0.001);
    CHECK(fabs(r.unit_progress - m.unit_progress) < 1e-6 && fabs(r.base_progress - m.base_progress) < 1e-6);
    {   /* v1.8.3: drive mode linked: starts as the horse, and Comfort coming in then changes nothing */
        taxi_meter h = r;
        taxi_ride_forget_sport(&h);
        CHECK(!h.sport && !h.fx_active && h.fx_stage == 0);
        CHECK(h.late && h.fare_won == r.fare_won && h.dist_m == r.dist_m && h.unit_progress == r.unit_progress);
        taxi_set_sport(&h, 0);
        CHECK(!h.sport && !h.fx_active);
    }
    {   /* the restored ride goes on exactly like the original one */
        r.running = 1;
        run(&m, 33, 300); run(&r, 33, 300);
        CHECK(r.fare_won == m.fare_won);
    }
    {   /* anything odd: nothing restored, the meter untouched */
        static const char *const broken[] = {
            "", "taxi-ride 2\nfare 5000\n", "fare 5000\n",
            "taxi-ride 1\nfare 5000\ndist_m 1\ndrive_s 1\nlow_s 1\nbase 0\nunit 0\nnight 0\nlate 0\nout 0\n",   /* no sport */
            "taxi-ride 1\nfare 5050\ndist_m 1\ndrive_s 1\nlow_s 1\nbase 0\nunit 0\nnight 0\nlate 0\nout 0\nsport 0\n",
            "taxi-ride 1\nfare 4700\ndist_m 1\ndrive_s 1\nlow_s 1\nbase 0\nunit 0\nnight 0\nlate 0\nout 0\nsport 0\n",
            "taxi-ride 1\nfare 5000\ndist_m -1\ndrive_s 1\nlow_s 1\nbase 0\nunit 0\nnight 0\nlate 0\nout 0\nsport 0\n",
            "taxi-ride 1\nfare 5000\ndist_m nan\ndrive_s 1\nlow_s 1\nbase 0\nunit 0\nnight 0\nlate 0\nout 0\nsport 0\n",
            "taxi-ride 1\nfare 5000\ndist_m 1\ndrive_s 1\nlow_s 1\nbase 0\nunit 1\nnight 0\nlate 0\nout 0\nsport 0\n",
            "taxi-ride 1\nfare 5000\ndist_m 1\ndrive_s 1\nlow_s 1\nbase 0\nunit 0\nnight 1\nlate 1\nout 0\nsport 0\n",
            "taxi-ride 1\nfare 5000\ndist_m 1\ndrive_s 1\nlow_s 1\nbase 0\nunit 0\nnight 2\nlate 0\nout 0\nsport 0\n",
            "taxi-ride 1\nfare 5000\ndist_m 1x\ndrive_s 1\nlow_s 1\nbase 0\nunit 0\nnight 0\nlate 0\nout 0\nsport 0\n",
            "taxi-ride 1\nfare 5000\ndist_m 1\ndrive_s 1\nlow_s 1\nbase 0\nunit 0\nnight 0\nlate 0\nout 0\nsport 0\nfare 99999900\n",
            0 };
        int i;
        for (i = 0; broken[i]; ++i) {
            taxi_init(&r); r.fare_won = 7700;
            CHECK(!taxi_ride_parse(&r, broken[i]) && r.fare_won == 7700 && r.running);
        }
        CHECK(!taxi_ride_parse(&r, 0));
        /* CRLF, blank lines and keys a later version may add are fine */
        snprintf(bad, sizeof bad, "taxi-ride 1\r\nfare 123400\r\n\nextra 5\ndist_m 1\ndrive_s 2\nlow_s 3\nbase 1\nunit 0.5\n"
                                  "night 0\nlate 0\nout 1\nsport 0");
        taxi_init(&r);
        CHECK(taxi_ride_parse(&r, bad) && r.fare_won == 123400 && r.out && r.unit_progress == 0.5 && !r.running);
        /* v1.8.7's 야간 is 심야 now; the discount and the ride's city come back, odd ones do not */
        snprintf(bad, sizeof bad, "taxi-ride 1\nfare 5000\ndist_m 1\ndrive_s 2\nlow_s 3\nbase 1\nunit 0\nnight 1\nlate 0\nout 0\nsport 0\n");
        taxi_init(&r);
        CHECK(taxi_ride_parse(&r, bad) && r.late && !r.discount && r.home == 0);
        r.discount = 1; r.home = 41110;
        CHECK(taxi_ride_format(&r, bad, sizeof bad) > 0);
        taxi_init(&r);
        CHECK(taxi_ride_parse(&r, bad) && r.late && r.discount && r.home == 41110);
        strcat(bad, "home 1.5\n");
        CHECK(!taxi_ride_parse(&r, bad));
    }
}

static void test_save_points(void) {
    taxi_session s; double t = 0.0; int i, stops = 0, fares = 0, due;
    taxi_session_init(&s);
    CHECK(s.saved_fare == -1);
    CHECK(taxi_session_save_due(&s, 0, 1) == TAXI_SAVE_NONE);          /* waiting: nothing to save */
    taxi_action(&s.meter, TAXI_ACT_RIDE);
    taxi_session_saved(&s);                                            /* the plugin saves on the button */
    CHECK(taxi_session_save_due(&s, 0, 1) == TAXI_SAVE_NONE);
    for (i = 0; i < 3000; ++i) {                                       /* 5 min of driving: never saved */
        t += 0.1; taxi_session_tick(&s, t, 50, 1);
        CHECK(taxi_session_save_due(&s, 50, 1) == TAXI_SAVE_NONE);
    }
    CHECK(taxi_session_save_due(&s, 0, 0) == TAXI_SAVE_NONE);          /* a lost sample says nothing */
    t += 0.1; taxi_session_tick(&s, t, 0, 1);
    CHECK(taxi_session_save_due(&s, 0, 1) == TAXI_SAVE_STOP);          /* the car stops */
    taxi_session_saved(&s);
    for (i = 0; i < 1200; ++i) {                                       /* stands 2 min: once per 100 won */
        t += 0.1; taxi_session_tick(&s, t, 0, 1);
        due = taxi_session_save_due(&s, 0, 1);
        if (due == TAXI_SAVE_STOP) ++stops;
        if (due == TAXI_SAVE_FARE) { ++fares; taxi_session_saved(&s); }
    }
    CHECK(stops == 0 && fares == 4);                                   /* 30 s per 100 won */
    CHECK(s.saved_fare == s.meter.fare_won);
    taxi_action(&s.meter, TAXI_ACT_RIDE);                              /* ended: nothing more */
    CHECK(taxi_session_save_due(&s, 30, 1) == TAXI_SAVE_NONE && taxi_session_save_due(&s, 0, 1) == TAXI_SAVE_NONE);
}

static void test_digits(void) {
    taxi_meter m; taxi_snapshot s; unsigned i;
    unsigned expect_fare[6];
    taxi_init(&m);
    snap(&m, &s);
    for (i = 0; i < 2; ++i) expect_fare[i] = TAXI_IMG_FARE_NORMAL + 10;
    expect_fare[2] = TAXI_IMG_FARE_NORMAL + 4; expect_fare[3] = TAXI_IMG_FARE_NORMAL + 8;
    expect_fare[4] = TAXI_IMG_FARE_NORMAL;     expect_fare[5] = TAXI_IMG_FARE_NORMAL;
    for (i = 0; i < 6; ++i) CHECK(s.image[i < 1 ? 37 : 10 + (i - 1)] == expect_fare[i]);   /* "  4800" */
    run(&m, 36.9, 120.5);             /* about 1.23 km (" 1.23"), 02:00 */
    snap(&m, &s);
    CHECK(s.image[15] == TAXI_IMG_METRIC_NORMAL + 10 && s.image[16] == TAXI_IMG_METRIC_NORMAL + 1 &&
          s.image[17] == TAXI_IMG_METRIC_NORMAL + 11 && s.image[18] == TAXI_IMG_METRIC_NORMAL + 2 &&
          s.image[19] == TAXI_IMG_METRIC_NORMAL + 3);                     /* 01.23 */
    CHECK(s.image[20] == TAXI_IMG_METRIC_NORMAL && s.image[21] == TAXI_IMG_METRIC_NORMAL + 2 &&
          s.image[22] == TAXI_IMG_METRIC_NORMAL + 12 && s.image[23] == TAXI_IMG_METRIC_NORMAL &&
          s.image[24] == TAXI_IMG_METRIC_NORMAL);                         /* 02:00 */
    m.fare_won = 123456;              /* all six digits */
    snap(&m, &s);
    CHECK(s.image[37] == TAXI_IMG_FARE_NORMAL + 1 && s.image[10] == TAXI_IMG_FARE_NORMAL + 2 &&
          s.image[11] == TAXI_IMG_FARE_NORMAL + 3 && s.image[12] == TAXI_IMG_FARE_NORMAL + 4 &&
          s.image[13] == TAXI_IMG_FARE_NORMAL + 5 && s.image[14] == TAXI_IMG_FARE_NORMAL + 6);
    m.fare_won = 1234567;             /* clamps to 999,999 instead of overflowing the six digits */
    snap(&m, &s);
    CHECK(s.image[37] == TAXI_IMG_FARE_NORMAL + 9);
    for (i = 0; i < 5; ++i) CHECK(s.image[10 + i] == TAXI_IMG_FARE_NORMAL + 9);
    m.drive_s = 3600.0 * 12 + 60.0 * 34 + 56; m.low_s = 3600.0 * 105;   /* 12:34:56 and clamped 99:59:59 */
    snap(&m, &s);
    CHECK(s.image[39] == TAXI_IMG_METRIC_NORMAL + 1 && s.image[40] == TAXI_IMG_METRIC_NORMAL + 2 &&
          s.image[41] == TAXI_IMG_METRIC_NORMAL + 12 && s.image[20] == TAXI_IMG_METRIC_NORMAL + 3 &&
          s.image[21] == TAXI_IMG_METRIC_NORMAL + 4 && s.image[23] == TAXI_IMG_METRIC_NORMAL + 5 &&
          s.image[24] == TAXI_IMG_METRIC_NORMAL + 6);
    CHECK(s.image[42] == TAXI_IMG_METRIC_NORMAL + 9 && s.image[43] == TAXI_IMG_METRIC_NORMAL + 9 &&
          s.image[25] == TAXI_IMG_METRIC_NORMAL + 5 && s.image[26] == TAXI_IMG_METRIC_NORMAL + 9 &&
          s.image[28] == TAXI_IMG_METRIC_NORMAL + 5 && s.image[29] == TAXI_IMG_METRIC_NORMAL + 9);
    m.drive_s = 3600.0 * 3 + 5; snap(&m, &s);                              /* 3:00:05: hours tens digit blank */
    CHECK(s.image[39] == TAXI_IMG_METRIC_NORMAL + 10 && s.image[40] == TAXI_IMG_METRIC_NORMAL + 3);
    m.drive_s = 0.0; snap(&m, &s);                                         /* 0:00:00 */
    CHECK(s.image[39] == TAXI_IMG_METRIC_NORMAL + 10 && s.image[40] == TAXI_IMG_METRIC_NORMAL);
    m.drive_s = 0.0; m.low_s = 0.0;
    m.dist_m = 123450.0;              /* 123.45 km: hundreds digit in slot 38 */
    snap(&m, &s);
    CHECK(s.image[38] == TAXI_IMG_METRIC_NORMAL + 1 && s.image[15] == TAXI_IMG_METRIC_NORMAL + 2 &&
          s.image[16] == TAXI_IMG_METRIC_NORMAL + 3 && s.image[18] == TAXI_IMG_METRIC_NORMAL + 4 &&
          s.image[19] == TAXI_IMG_METRIC_NORMAL + 5);
    m.dist_m = 5.0e6;                 /* clamps to 999.99 km */
    snap(&m, &s);
    CHECK(s.image[38] == TAXI_IMG_METRIC_NORMAL + 9 && s.image[15] == TAXI_IMG_METRIC_NORMAL + 9 &&
          s.image[19] == TAXI_IMG_METRIC_NORMAL + 9);
    m.dist_m = 7000.0;                /* 7.00 km: both leading digits blank again */
    snap(&m, &s);
    CHECK(s.image[38] == TAXI_IMG_METRIC_NORMAL + 10 && s.image[15] == TAXI_IMG_METRIC_NORMAL + 10);
    m.dist_m = 0.0;
}

static void test_sport_transform_and_horse(void) {
    taxi_meter m; taxi_snapshot s;
    taxi_init(&m);
    taxi_set_sport(&m, 1);
    snap(&m, &s);
    CHECK(s.image[9] >= TAXI_IMG_FX && s.image[9] <= TAXI_IMG_FX + TAXI_FX_STAGES - 1);
    CHECK(s.image[0] == TAXI_IMG_BG_SPORT && s.image[8] >= TAXI_IMG_GAUGE_SPORT);
    run(&m, 60, 1.5);
    snap(&m, &s);
    CHECK(s.image[9] >= TAXI_IMG_UNICORN && s.image[9] <= TAXI_IMG_UNICORN + TAXI_SPRITE_FRAMES - 1);
    taxi_set_sport(&m, 0);
    CHECK(!m.fx_active);              /* switching off plays no effect */
    {
        taxi_meter m2; taxi_snapshot s2;
        taxi_init(&m2); taxi_action(&m2, TAXI_ACT_RIDE); taxi_set_sport(&m2, 1); snap(&m2, &s2);   /* ride ended: the effect lies down */
        CHECK(!m2.running && s2.image[9] >= TAXI_IMG_FXREST && s2.image[9] < TAXI_IMG_FXREST + TAXI_FX_STAGES);
    }
    run(&m, 60, 0.3);
    snap(&m, &s);
    CHECK(s.image[9] >= TAXI_IMG_HORSE && s.image[9] <= TAXI_IMG_HORSE + TAXI_SPRITE_FRAMES - 1);
    CHECK(fabs(taxi_multiplier(&m) - 1.0) < 1e-9);
}

static void test_gauge_and_remaining_distance(void) {
    taxi_meter m; taxi_snapshot s;
    taxi_init(&m);
    snap(&m, &s);
    CHECK(s.base_phase && s.remaining_m == 1600 && s.image[8] == TAXI_IMG_GAUGE_NORMAL);
    run(&m, 72, 40);                  /* 800 m = half of the base distance */
    snap(&m, &s);
    CHECK(s.base_phase && s.remaining_m == 800 && s.image[8] == TAXI_IMG_GAUGE_NORMAL + 10);
    run(&m, 72, 45);                  /* now in the per-131 m phase */
    snap(&m, &s);
    CHECK(!s.base_phase && s.remaining_m > 0 && s.remaining_m <= 131);
}

static void test_distance_has_no_leading_zero(void) {
    taxi_meter m; taxi_snapshot s;
    taxi_init(&m);
    snap(&m, &s);
    CHECK(s.image[15] == TAXI_IMG_METRIC_NORMAL + 10 && s.image[16] == TAXI_IMG_METRIC_NORMAL);   /* " 0.00" */
    run(&m, 72, 100);                 /* 2 km */
    snap(&m, &s);
    CHECK(s.image[15] == TAXI_IMG_METRIC_NORMAL + 10 && s.image[16] == TAXI_IMG_METRIC_NORMAL + 2);
    run(&m, 72, 450);                 /* 11 km */
    snap(&m, &s);
    CHECK(s.image[15] == TAXI_IMG_METRIC_NORMAL + 1 && s.image[16] == TAXI_IMG_METRIC_NORMAL + 1);
}

static void test_invalid_speed_pauses_the_meter(void) {
    taxi_meter m;
    int i;
    taxi_init(&m);
    taxi_action(&m, TAXI_ACT_SPORT);
    for (i = 0; i < 100; ++i) taxi_tick(&m, 72.0, 0.1, 1);
    { int fare = m.fare_won; double d = m.dist_m, t = m.drive_s, lo = m.low_s;
      for (i = 0; i < 600; ++i) taxi_tick(&m, 72.0, 0.1, 0);       /* link lost for 60 s */
      CHECK(m.fare_won == fare && m.dist_m == d && m.drive_s == t && m.low_s == lo); }
    taxi_tick(&m, 0.0 / 0.0 + 1.0e308 * 10.0, 0.1, 1);             /* NaN / inf are treated as a stop */
    taxi_tick(&m, -5.0, 0.1, 1);
    CHECK(m.dist_m >= 0.0);
}

/* v1.8.2: without a speed the horse walks at its standstill pace during a ride, and lies still once the ride is ended. */
static void test_horse_walks_without_speed(void) {
    int sport, i;
    for (sport = 0; sport < 2; ++sport) {
        taxi_meter lost, still, ended;
        int steps = 0, last = 0;
        taxi_init(&lost);
        taxi_set_sport(&lost, sport);
        still = lost;
        for (i = 0; i < 400; ++i) {                               /* 10 s in the plugin's 25 ms ticks */
            taxi_tick(&lost, 0.0, 0.025, 0);
            taxi_tick(&still, 0.0, 0.025, 1);
            CHECK(lost.frame_index == still.frame_index);
            if (lost.frame_index != last) { ++steps; last = lost.frame_index; }
        }
        CHECK(steps >= 20);
        CHECK(lost.fare_won == TAXI_BASE_FARE_WON && lost.dist_m == 0.0 && lost.drive_s == 0.0 && lost.low_s == 0.0 &&
              lost.unit_progress == 0.0);
        ended = lost;
        taxi_action(&ended, TAXI_ACT_RIDE);
        for (i = 0; i < 400; ++i) taxi_tick(&ended, 0.0, 0.025, 0);
        CHECK(!ended.running && ended.frame_index == 0);
    }
}

static void test_text_pieces(void) {
    taxi_meter m; taxi_snapshot s;
    taxi_init(&m);
    snap(&m, &s);
    CHECK(s.image[30] == TAXI_IMG_SURCH_NORMAL && s.image[31] == TAXI_IMG_NEXTLBL_NORMAL);       /* none, base distance */
    CHECK(s.image[32] == TAXI_IMG_NEXTDIG_NORMAL + 1 && s.image[33] == TAXI_IMG_NEXTDIG_NORMAL + 6 &&
          s.image[34] == TAXI_IMG_NEXTDIG_NORMAL && s.image[35] == TAXI_IMG_NEXTDIG_NORMAL &&
          s.image[36] == TAXI_IMG_NEXTUNIT_NORMAL);                                                /* "1600" + m */
    run(&m, 72, 40);                  /* 800 m left of the base distance */
    snap(&m, &s);
    CHECK(s.image[32] == TAXI_IMG_NEXTDIG_NORMAL + 8 && s.image[33] == TAXI_IMG_NEXTDIG_NORMAL &&
          s.image[34] == TAXI_IMG_NEXTDIG_NORMAL && s.image[35] == TAXI_IMG_NEXTDIG_NORMAL + 11 &&
          s.image[36] == TAXI_IMG_NEXTUNIT_BLANK);                    /* "800m": left-aligned, the m right behind it */
    taxi_action(&m, TAXI_ACT_LATE); taxi_action(&m, TAXI_ACT_OUT);
    snap(&m, &s);
    CHECK(s.image[30] == TAXI_IMG_SURCH_NORMAL + 2 * 2 + 1 && s.image[31] == TAXI_IMG_NEXTLBL_NORMAL + 1);
    CHECK(s.image[32] == TAXI_IMG_NEXTDIG_NORMAL + 10 && s.image[33] == TAXI_IMG_NEXTDIG_NORMAL + 10 &&
          s.image[34] == TAXI_IMG_NEXTDIG_NORMAL + 10 && s.image[35] == TAXI_IMG_NEXTDIG_NORMAL + 10 &&
          s.image[36] == TAXI_IMG_NEXTUNIT_BLANK);                  /* after the base distance nothing is read out */
    run(&m, 72, 100);
    taxi_action(&m, TAXI_ACT_SPORT);
    snap(&m, &s);
    CHECK(s.image[30] == TAXI_IMG_SURCH_SPORT + 2 * 2 + 1 && s.image[36] == TAXI_IMG_NEXTUNIT_BLANK);
    CHECK(s.image[32] == TAXI_IMG_NEXTDIG_SPORT + 10 && s.image[33] == TAXI_IMG_NEXTDIG_SPORT + 10);   /* under 100 m: blank blank */
}

static void test_readout_is_quantised_and_throttled(void) {
    taxi_meter m; taxi_snapshot s;
    taxi_session ss;
    unsigned models[TAXI_SLOTS], images[TAXI_SLOTS];
    int i, k, n, updates = 0;
    double t = 50.0;
    taxi_init(&m);
    run(&m, 72, 1.0);                 /* 20 m driven: 1580 m left, shown in 10 m steps (rounded up) */
    snap(&m, &s);
    CHECK(s.remaining_m == 1580 || s.remaining_m == 1579);
    CHECK(s.image[34] == TAXI_IMG_NEXTDIG_NORMAL + 8 && s.image[35] == TAXI_IMG_NEXTDIG_NORMAL);   /* "1580" */
    taxi_session_init(&ss);
    taxi_action(&ss.meter, TAXI_ACT_RIDE);
    taxi_session_tick(&ss, t, 130, 1);
    taxi_session_changes(&ss, 1, models, images);
    for (i = 0; i < 80; ++i) {         /* 2 s at 130 km/h, polled every 25 ms */
        t += 0.025;
        taxi_session_tick(&ss, t, 130, 1);
        n = taxi_session_changes(&ss, 0, models, images);
        for (k = 0; k < n; ++k) if (models[k] >= TAXI_MODEL_NEXT_DIG0 && models[k] <= TAXI_MODEL_NEXT_DIG0 + 3) { ++updates; break; }
    }
    CHECK(updates >= 1 && updates <= 9);   /* at most 4 per second */
    t += 0.3; taxi_session_tick(&ss, t, 130, 1);
    n = taxi_session_changes(&ss, 1, models, images);
    CHECK(n == TAXI_SLOTS);                /* a forced redraw is never held back */
}

static void test_horse_rests_when_the_ride_is_ended(void) {
    taxi_meter m; taxi_snapshot s;
    taxi_init(&m);
    run(&m, 60, 5);
    snap(&m, &s);
    CHECK(s.image[9] >= TAXI_IMG_HORSE && s.image[9] <= TAXI_IMG_HORSE + TAXI_SPRITE_FRAMES - 1);
    taxi_action(&m, TAXI_ACT_RIDE);                    /* end the ride */
    snap(&m, &s);
    CHECK(s.image[9] == TAXI_IMG_REST_NORMAL);
    taxi_action(&m, TAXI_ACT_SPORT);
    run(&m, 0, 2.0);                                   /* let the transform effect finish */
    snap(&m, &s);
    CHECK(s.image[9] == TAXI_IMG_REST_SPORT);
    taxi_action(&m, TAXI_ACT_RIDE);                    /* start again: back to galloping frames */
    run(&m, 60, 1);
    snap(&m, &s);
    CHECK(s.image[9] >= TAXI_IMG_UNICORN && s.image[9] <= TAXI_IMG_UNICORN + TAXI_SPRITE_FRAMES - 1);
}

static void test_session_steps_and_changes(void) {
    taxi_session s;
    unsigned models[TAXI_SLOTS], images[TAXI_SLOTS];
    double t = 100.0;
    int i;
    taxi_session_init(&s);
    taxi_action(&s.meter, TAXI_ACT_RIDE);
    CHECK(taxi_session_changes(&s, 0, models, images) == TAXI_SLOTS);   /* nothing shown yet */
    CHECK(taxi_session_changes(&s, 0, models, images) == 0);
    CHECK(taxi_session_changes(&s, 1, models, images) == TAXI_SLOTS);   /* forced redraw */
    s.meter.late_pct = 20;
    taxi_action(&s.meter, TAXI_ACT_LATE);
    {   /* the late-night button, the surcharge summary and the "next 100 won" label change; nothing else */
        int n = taxi_session_changes(&s, 0, models, images), seen_btn = 0, seen_sur = 0, seen_lbl = 0;
        for (i = 0; i < n; ++i) {
            if (models[i] == TAXI_MODEL_BTN_LATE) seen_btn = (images[i] == TAXI_IMG_BTN_LATE_ON);
            else if (models[i] == TAXI_MODEL_SURCH) seen_sur = (images[i] == TAXI_IMG_SURCH_NORMAL + 2);
            else if (models[i] == TAXI_MODEL_NEXT_LBL) seen_lbl = (images[i] == TAXI_IMG_NEXTLBL_NORMAL + 1);
            else if (models[i] == TAXI_MODEL_NEXT_UNIT) CHECK(images[i] == TAXI_IMG_NEXTUNIT_BLANK);
            else if (models[i] < TAXI_MODEL_NEXT_DIG0 || models[i] > TAXI_MODEL_NEXT_DIG0 + 3) CHECK(0);   /* only the readout digits besides */
        }
        CHECK(seen_btn && seen_sur && seen_lbl);
    }
    taxi_session_tick(&s, t, 72, 1);                                    /* first call only starts the clock */
    CHECK(s.meter.dist_m == 0.0);
    for (i = 0; i < 30; ++i) { t += 0.1; taxi_session_tick(&s, t, 72, 1); }
    CHECK(s.meter.dist_m > 59.0 && s.meter.dist_m < 61.0);              /* 3 s at 72 km/h */
    t += 30.0; taxi_session_tick(&s, t, 72, 1);                         /* a 30 s stall books at most 0.5 s */
    CHECK(s.meter.dist_m < 71.0);
    taxi_session_resume(&s);
    t += 60.0; taxi_session_tick(&s, t, 72, 1);                         /* the hidden minute is not charged */
    CHECK(s.meter.dist_m < 71.0);
    t += 0.1; taxi_session_tick(&s, t, 72, 1);
    CHECK(s.meter.dist_m > 70.0);
    {   int before = s.meter.fare_won; t -= 5.0; taxi_session_tick(&s, t, 72, 1);   /* clock going backwards */
        CHECK(s.meter.fare_won == before); }
}

static void test_app_opens_waiting(void) {
    taxi_session s; taxi_snapshot snapv;
    double t = 10.0; int i;
    taxi_session_init(&s);
    CHECK(!s.meter.running);
    taxi_snapshot_build(&s.meter, &snapv);
    CHECK(snapv.image[5] == TAXI_IMG_BTN_RIDE_START && snapv.image[9] == TAXI_IMG_REST_NORMAL);
    for (i = 0; i < 50; ++i) { t += 0.1; taxi_session_tick(&s, t, 60, 1); }
    CHECK(s.meter.dist_m == 0.0 && s.meter.drive_s == 0.0 && s.meter.fare_won == 4800);   /* nothing counted */
    taxi_action(&s.meter, TAXI_ACT_RIDE);
    for (i = 0; i < 10; ++i) { t += 0.1; taxi_session_tick(&s, t, 72, 1); }
    CHECK(s.meter.running && s.meter.dist_m > 19.0 && s.meter.dist_m < 21.0);
}

static void test_speed_gate(void) {
    double v = -1.0;
    CHECK(taxi_speed_gate(42, 1650, &v) == TAXI_GATE_OK && v == 42.0);
    CHECK(taxi_speed_gate(0, 0, &v) == TAXI_GATE_OK && v == 0.0);              /* parked, engine off */
    CHECK(taxi_speed_gate(37, 0, &v) == TAXI_GATE_ENGINE_OFF && v == 0.0);     /* engine off but a speed: 0 */
    CHECK(taxi_speed_gate(255, 800, &v) == TAXI_GATE_BAD && v == 0.0);         /* impossible: ignored */
    CHECK(taxi_speed_gate(255, 0, &v) == TAXI_GATE_OK && v == 0.0);            /* v1.7.1: engine off, DME default */
    CHECK(taxi_speed_gate(251, -1, &v) == TAXI_GATE_BAD);
    CHECK(taxi_speed_gate(250, 7000, &v) == TAXI_GATE_OK && v == 250.0);
    CHECK(taxi_speed_gate(30, -1, &v) == TAXI_GATE_OK && v == 30.0);           /* rpm unknown: speed as before */
    CHECK(taxi_speed_gate(-1, 900, &v) == TAXI_GATE_NONE && v == 0.0);
    {   /* engine off for 60 s in a ride: no distance, the waiting time runs */
        taxi_meter m; int i, g; taxi_init(&m);
        for (i = 0; i < 600; ++i) { g = taxi_speed_gate(37, 0, &v); taxi_tick(&m, v, 0.1, g <= TAXI_GATE_ENGINE_OFF); }
        CHECK(m.dist_m == 0.0 && m.low_s > 59.0);
        for (i = 0; i < 100; ++i) { g = taxi_speed_gate(255, 900, &v); taxi_tick(&m, v, 0.1, g <= TAXI_GATE_ENGINE_OFF); }
        CHECK(m.dist_m == 0.0 && m.low_s < 61.0);                             /* impossible values pause */
    }
}

static void test_every_slot_has_a_distinct_model(void) {
    int i, j;
    for (i = 0; i < TAXI_SLOTS; ++i)
        for (j = i + 1; j < TAXI_SLOTS; ++j) CHECK(taxi_slot_model[i] != taxi_slot_model[j]);
    CHECK(taxi_slot_model[0] == TAXI_MODEL_BG && taxi_slot_model[29] == TAXI_MODEL_LOW0 + 4);
}

static void test_driving_modes(void) {
    CHECK(taxi_mode_sport(TAXI_MODE_SPORT) == 1);
    CHECK(taxi_mode_sport(TAXI_MODE_SPORT_PLUS) == 1);
    CHECK(taxi_mode_sport(TAXI_MODE_SPORT_INDIVIDUAL) == 1);
    CHECK(taxi_mode_sport(TAXI_MODE_COMFORT) == 0);
    CHECK(taxi_mode_sport(TAXI_MODE_ECO_PRO) == 0);
    CHECK(taxi_mode_sport(TAXI_MODE_ECO_PRO_INDIVIDUAL) == 0);
    CHECK(taxi_mode_sport(TAXI_MODE_ADAPTIVE) == 0);
    CHECK(taxi_mode_sport(TAXI_MODE_UNKNOWN) == -1);
    CHECK(taxi_mode_sport(TAXI_MODE_COUNT) == -1);
    CHECK(!strcmp(taxi_mode_name(TAXI_MODE_SPORT_INDIVIDUAL), "SPORT INDIVIDUAL"));
    CHECK(!strcmp(taxi_mode_name(42), "unknown"));
    /* v1.7.0: CF0 values found on the car (docs/MOST_signals.md) */
    CHECK(taxi_mode_from_cf0(0x01) == TAXI_MODE_SPORT && taxi_mode_from_cf0(0x02) == TAXI_MODE_SPORT_PLUS);
    CHECK(taxi_mode_from_cf0(0x03) == TAXI_MODE_SPORT_INDIVIDUAL && taxi_mode_from_cf0(0x04) == TAXI_MODE_COMFORT);
    CHECK(taxi_mode_from_cf0(0x05) == TAXI_MODE_COMFORT_PLUS && taxi_mode_from_cf0(0x07) == TAXI_MODE_ECO_PRO);
    CHECK(taxi_mode_from_cf0(0x08) == TAXI_MODE_ECO && taxi_mode_from_cf0(0x09) == TAXI_MODE_ECO_PRO_INDIVIDUAL);
    /* v1.7.2: 0A is ADAPTIVE (car marks); every value not seen yet is OTHER (sports+ off), as are 00/FF (no data) */
    CHECK(taxi_mode_from_cf0(0x0A) == TAXI_MODE_ADAPTIVE && taxi_mode_from_cf0(0x06) == TAXI_MODE_OTHER);
    CHECK(taxi_mode_from_cf0(0x0B) == TAXI_MODE_OTHER);
    CHECK(taxi_mode_from_cf0(0x00) == TAXI_MODE_OTHER && taxi_mode_from_cf0(0xFF) == TAXI_MODE_OTHER);
    CHECK(taxi_mode_sport(taxi_mode_from_cf0(0x06)) == 0 && taxi_mode_sport(taxi_mode_from_cf0(0x07)) == 0);
    CHECK(taxi_mode_from_cf0(-1) == TAXI_MODE_UNKNOWN);
    {   /* v1.8.5: the same numbers from the HMI, as text */
        static const struct { const char *text; int mode; } cds[] = {{"{\"mode\":4}", 4}, {"{\"mode\": 3 }", 3}, {"{\"mode\":10}", 10},
            {"{\"mode\":0}", 0}, {"{\"error\":401}", -1}, {"{\"mode\":-1}", -1}, {"{\"mode\":4000000000}", -1}, {"{\"mode\":", -1}, {"", -1}};
        unsigned n, k;
        for (n = 0; n < sizeof cds / sizeof cds[0]; ++n) {
            unsigned short w[40];
            for (k = 0; cds[n].text[k]; ++k) w[k] = (unsigned char)cds[n].text[k];
            w[k] = 0;
            CHECK(taxi_cds_mode(w) == cds[n].mode);
        }
        CHECK(taxi_cds_mode(0) == -1);
    }
    {
        int v;
        for (v = 1; v <= 3; ++v) CHECK(taxi_mode_sport(taxi_mode_from_cf0(v)) == 1);
        for (v = 4; v <= 0xff; ++v) CHECK(taxi_mode_sport(taxi_mode_from_cf0(v)) == 0);   /* unseen values: off */
    }
    CHECK(!strcmp(taxi_mode_name(TAXI_MODE_COMFORT_PLUS), "COMFORT PLUS") && !strcmp(taxi_mode_name(TAXI_MODE_ECO), "ECO"));
}

static void test_discount(void) {
    taxi_meter m; taxi_snapshot s;
    taxi_init(&m);
    m.fare_won = 19600;
    taxi_action(&m, TAXI_ACT_DISCOUNT);                                /* v1.9.1: nothing during a ride */
    snap(&m, &s);
    CHECK(!m.discount && s.fare_won == 19600 && s.image[1] == TAXI_IMG_BTN_DISCOUNT_DIM && s.image[30] == TAXI_IMG_SURCH_NORMAL);
    taxi_action(&m, TAXI_ACT_RIDE); snap(&m, &s);
    CHECK(s.image[1] == TAXI_IMG_BTN_DISCOUNT_OFF);
    taxi_action(&m, TAXI_ACT_DISCOUNT);
    snap(&m, &s);
    CHECK(s.fare_won == 9000 && m.fare_won == 19600);
    CHECK(s.image[10] == TAXI_IMG_FARE_NORMAL + 10 && s.image[11] == TAXI_IMG_FARE_NORMAL + 9 && s.image[12] == TAXI_IMG_FARE_NORMAL &&
          s.image[14] == TAXI_IMG_FARE_NORMAL);                       /* "  9000" */
    CHECK(s.image[1] == TAXI_IMG_BTN_DISCOUNT_ON && s.image[30] == TAXI_IMG_SURCH_DISC_NORMAL);
    m.fare_won = 4800; CHECK(taxi_shown_fare(&m) == 2000);
    m.fare_won = 20000; CHECK(taxi_shown_fare(&m) == 10000);
    m.late = m.out = m.sport = 1; m.late_pct = 40; snap(&m, &s);
    CHECK(s.image[30] == TAXI_IMG_SURCH_DISC_SPORT + 5);
    taxi_action(&m, TAXI_ACT_DISCOUNT);
    CHECK(taxi_shown_fare(&m) == 20000);
    taxi_action(&m, TAXI_ACT_DISCOUNT); taxi_action(&m, TAXI_ACT_RIDE);      /* goes on: from the full fare */
    CHECK(!m.discount && m.running && taxi_shown_fare(&m) == 20000);
    taxi_action(&m, TAXI_ACT_RIDE); taxi_action(&m, TAXI_ACT_DISCOUNT);
    CHECK(m.discount && taxi_shown_fare(&m) == 10000);
    taxi_action(&m, TAXI_ACT_RESET);
    CHECK(!m.discount && m.running && taxi_shown_fare(&m) == 4800);
}

static void test_automatic_surcharges(void) {
    static const int want[24] = {40, 40, 20, 20, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 20, 40};
    taxi_auto a; taxi_meter m; double t = 100.0; int i;
    for (i = 0; i < 24; ++i) CHECK(taxi_late_pct(i) == want[i]);
    taxi_init(&m); m.running = 0; taxi_auto_init(&a);
    CHECK(taxi_auto_step(&a, &m, t, 1, -1, 0) == 0 && !m.late);                       /* no clock, no position: nothing */
    CHECK(taxi_auto_step(&a, &m, t, 1, 0, 0) == 0);
    CHECK(taxi_auto_step(&a, &m, t, 1, 20, 0) == TAXI_AUTO_LATE && m.late && m.late_pct == 20);
    CHECK(taxi_auto_step(&a, &m, t, 1, 40, 0) == 0 && m.late && m.late_pct == 40);
    taxi_action(&m, TAXI_ACT_LATE);                                                    /* the button, until the hours change */
    CHECK(taxi_auto_step(&a, &m, t, 1, 40, 0) == 0 && !m.late);
    CHECK(taxi_auto_step(&a, &m, t, 1, 20, 0) == TAXI_AUTO_LATE && m.late);
    CHECK(taxi_auto_step(&a, &m, t, 1, 0, 0) == TAXI_AUTO_LATE && !m.late && m.late_pct == 40);
    CHECK(taxi_auto_step(&a, &m, t, 1, 0, 11110) == 0 && m.home == 0);                /* not riding: no city of its own */
    m.running = 1;
    CHECK(taxi_auto_step(&a, &m, t, 1, 0, 11110) == 0 && m.home == 11110 && !m.out);
    for (i = 0; i < 9; ++i) CHECK(taxi_auto_step(&a, &m, t += 1, 1, 0, 41130) == 0 && !m.out);
    CHECK(taxi_auto_step(&a, &m, t += 1, 1, 0, 11110) == 0);                           /* back within 10 s: nothing */
    for (i = 0; i <= 9; ++i) CHECK(taxi_auto_step(&a, &m, t += 1, 1, 0, 41130) == 0 && !m.out);
    CHECK(taxi_auto_step(&a, &m, t += 1, 1, 0, 41130) == TAXI_AUTO_OUT && m.out);
    CHECK(taxi_auto_step(&a, &m, t += 99, 1, 0, 0) == 0 && m.out);                    /* a tunnel: as it was */
    taxi_action(&m, TAXI_ACT_OUT);
    CHECK(taxi_auto_step(&a, &m, t += 99, 1, 0, 41130) == 0 && !m.out);               /* the button, until the city changes */
    taxi_auto_step(&a, &m, t += 1, 1, 0, 41110);
    CHECK(taxi_auto_step(&a, &m, t += 11, 1, 0, 41110) == TAXI_AUTO_OUT && m.out);
    taxi_auto_step(&a, &m, t += 1, 1, 0, 11110);
    CHECK(taxi_auto_step(&a, &m, t += 11, 1, 0, 11110) == TAXI_AUTO_OUT && !m.out);
    taxi_auto_step(&a, &m, t += 1, 1, 0, 41110); taxi_auto_step(&a, &m, t += 11, 1, 0, 41110);
    CHECK(m.out);
    taxi_action(&m, TAXI_ACT_RIDE); taxi_action(&m, TAXI_ACT_RESET);                  /* a new ride: this city is its own */
    CHECK(taxi_auto_step(&a, &m, t += 1, 1, 0, 41110) == TAXI_AUTO_OUT && m.home == 41110 && !m.out);
    taxi_auto_init(&a);                                                                /* switched off: only the rate */
    CHECK(taxi_auto_step(&a, &m, t += 1, 0, 20, 11110) == 0 && !m.late && m.late_pct == 20 && !m.out);
    {   /* after a restart elsewhere the ride goes on: at once out of its city */
        taxi_auto_init(&a);
        CHECK(taxi_auto_step(&a, &m, t += 1, 1, 0, 11110) == TAXI_AUTO_OUT && m.out && m.home == 41110);
    }
}

static int position(const char *text, int *lat, int *lon) {
    unsigned short w[200]; int k;
    for (k = 0; text[k]; ++k) w[k] = (unsigned char)text[k];
    w[k] = 0;
    return taxi_cds_position(w, lat, lon);
}
static void test_cities(void) {
    int lat = 0, lon = 0, seoul = taxi_city_at(37566300, 126977900);     /* public places: 서울시청 */
    CHECK(seoul == 11110 && taxi_city_at(37497900, 127027600) == seoul);  /* 강남역: another 구, the same city */
    CHECK(taxi_city_at(37263600, 127028600) == 41111 && taxi_city_at(37290000, 127050000) == 41111);   /* 수원 */
    CHECK(taxi_city_at(37420000, 127126700) == 41131 && taxi_city_at(37478600, 126864600) == 41210);   /* 성남, 광명 */
    CHECK(taxi_city_at(37456300, 126705200) / 1000 == 28 && taxi_city_at(33499600, 126531200) == 50110);   /* 인천, 제주 */
    CHECK(taxi_city_at(35160000, 126851600) != taxi_city_at(34811900, 126392300));                       /* 광주, 목포 */
    CHECK(taxi_city_at(36000000, 125000000) == 0 && taxi_city_at(0, 0) == 0 && taxi_city_at(90000000, 180000000) == 0 &&
          taxi_city_at(-90000000, -180000000) == 0);
    CHECK(position("{\"GPSPosition\":{\"latitude\":37.123456789,\"longitude\":127.05,\"altitude\":12}}", &lat, &lon) &&
          lat == 37123456 && lon == 127050000);
    CHECK(position("{\"latitude\": -1.5, \"longitude\": -0.25}", &lat, &lon) && lat == -1500000 && lon == -250000);
    CHECK(!position("{\"GPSPosition\":{\"latitude\":null,\"longitude\":127.05}}", &lat, &lon));
    CHECK(!position("{\"error\":401}", &lat, &lon) && !position("", &lat, &lon) && !taxi_cds_position(0, &lat, &lon));
    CHECK(!position("{\"latitude\":0,\"longitude\":0}", &lat, &lon) && !position("{\"latitude\":999,\"longitude\":1}", &lat, &lon));
    CHECK(!position("{\"latitude\"", &lat, &lon) && !position("{\"latitude\":37.1,\"longitude", &lat, &lon));
}

int main(void) {
    test_discount();
    test_automatic_surcharges();
    test_cities();
    test_driving_modes();
    test_base_fare_holds_for_1600_m();
    test_surcharge_skips_base_distance();
    test_multiplier_combinations();
    test_low_speed_time_fare();
    test_ride_button();
    test_reset_button();
    test_ride_save_and_restore();
    test_save_points();
    test_digits();
    test_sport_transform_and_horse();
    test_gauge_and_remaining_distance();
    test_distance_has_no_leading_zero();
    test_text_pieces();
    test_horse_rests_when_the_ride_is_ended();
    test_readout_is_quantised_and_throttled();
    test_invalid_speed_pauses_the_meter();
    test_horse_walks_without_speed();
    test_session_steps_and_changes();
    test_every_slot_has_a_distinct_model();
    test_app_opens_waiting();
    test_speed_gate();
    if (failures) { fprintf(stderr, "%d check(s) failed\n", failures); return 1; }
    puts("taxi meter tests passed");
    return 0;
}
