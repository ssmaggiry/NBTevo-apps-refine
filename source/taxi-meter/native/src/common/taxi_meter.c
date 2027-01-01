#include "taxi_meter.h"

#include <math.h>
#include <string.h>

const unsigned taxi_slot_model[TAXI_SLOTS] = {
    TAXI_MODEL_BG, TAXI_MODEL_BTN_DISCOUNT, TAXI_MODEL_BTN_LATE, TAXI_MODEL_BTN_OUT, TAXI_MODEL_BTN_SPORT,
    TAXI_MODEL_BTN_RIDE, TAXI_MODEL_LBL_WON, TAXI_MODEL_FOOTER, TAXI_MODEL_GAUGE, TAXI_MODEL_SPRITE,
    TAXI_MODEL_FARE0, TAXI_MODEL_FARE0 + 1, TAXI_MODEL_FARE0 + 2, TAXI_MODEL_FARE0 + 3, TAXI_MODEL_FARE0 + 4,
    TAXI_MODEL_DIST0, TAXI_MODEL_DIST0 + 1, TAXI_MODEL_DIST0 + 2, TAXI_MODEL_DIST0 + 3, TAXI_MODEL_DIST0 + 4,
    TAXI_MODEL_DRIVE0, TAXI_MODEL_DRIVE0 + 1, TAXI_MODEL_DRIVE0 + 2, TAXI_MODEL_DRIVE0 + 3, TAXI_MODEL_DRIVE0 + 4,
    TAXI_MODEL_LOW0, TAXI_MODEL_LOW0 + 1, TAXI_MODEL_LOW0 + 2, TAXI_MODEL_LOW0 + 3, TAXI_MODEL_LOW0 + 4,
    TAXI_MODEL_SURCH, TAXI_MODEL_NEXT_LBL,
    TAXI_MODEL_NEXT_DIG0, TAXI_MODEL_NEXT_DIG0 + 1, TAXI_MODEL_NEXT_DIG0 + 2, TAXI_MODEL_NEXT_DIG0 + 3,
    TAXI_MODEL_NEXT_UNIT,
    TAXI_MODEL_FARE_HI0,                                  /* fare digit 0 (leftmost); 1..5 are slots 10..14 */
    TAXI_MODEL_DIST_HI,
    TAXI_MODEL_DRIVE_HI0, TAXI_MODEL_DRIVE_HI0 + 1, TAXI_MODEL_DRIVE_HI0 + 2,
    TAXI_MODEL_LOW_HI0, TAXI_MODEL_LOW_HI0 + 1, TAXI_MODEL_LOW_HI0 + 2,
    TAXI_MODEL_BTN_RESET
};

static double clampd(double v, double lo, double hi) { return v < lo ? lo : (v > hi ? hi : v); }
static int clampi(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static double maxd(double a, double b) { return a > b ? a : b; }
static double mind(double a, double b) { return a < b ? a : b; }
static int finite_number(double v) { return v == v && v - v == 0.0; }
/* Same result as C99 round() for the non-negative values used here, without needing it from the target libm.
 * floor(x + 0.5) would be wrong for x just below a half, where the sum rounds up. */
static double round_nearest(double x) { double f = floor(x); return (x - f >= 0.5) ? f + 1.0 : f; }

static int has_surcharge(const taxi_meter *m) { return m->late || m->out || m->sport; }

void taxi_reset_ride(taxi_meter *m) {
    m->fare_won = TAXI_BASE_FARE_WON;
    m->discount = 0;
    m->home = 0;
    m->dist_m = m->drive_s = m->low_s = 0.0;
    m->base_progress = m->unit_progress = 0.0;
    m->frame_index = 0;
    m->frame_accum_s = 0.0;
}

void taxi_init(taxi_meter *m) {
    memset(m, 0, sizeof *m);
    m->running = 1;
    m->late_pct = 40;
    taxi_reset_ride(m);
}

void taxi_set_sport(taxi_meter *m, int on) {
    on = on ? 1 : 0;
    if (m->sport == on) return;
    m->sport = on;
    m->fx_active = on;       /* the transform effect plays only when sports+ is switched on */
    m->fx_elapsed_s = 0.0;
    m->fx_stage = 0;
}

int taxi_action(taxi_meter *m, unsigned id) {
    switch (id) {
    case TAXI_ACT_DISCOUNT: if (!m->running) m->discount = !m->discount; return 1;
    case TAXI_ACT_LATE:  m->late = !m->late; return 1;
    case TAXI_ACT_OUT:   m->out = !m->out; return 1;
    case TAXI_ACT_SPORT: taxi_set_sport(m, !m->sport); return 1;
    case TAXI_ACT_RIDE:
        if (m->running) { m->running = 0; m->frame_index = 0; m->frame_accum_s = 0.0; }
        else { m->running = 1; m->discount = 0; }   /* v1.8.0: continues the (full) fare; 리셋 후 시작 starts over */
        return 1;
    case TAXI_ACT_RESET:
        if (!m->running) { taxi_reset_ride(m); m->running = 1; }   /* ignored during a ride (drawn dimmed then) */
        return 1;
    default: return 0;
    }
}

double taxi_multiplier(const taxi_meter *m) {
    double night = m->late ? m->late_pct / 100.0 : 0.0;
    double out = m->out ? 0.20 : 0.0;
    double sport = m->sport ? 0.50 : 0.0;
    return round_nearest((1.0 + night + out + sport) * 100.0) / 100.0;
}

int taxi_shown_fare(const taxi_meter *m) {
    int fare = clampi(m->fare_won, 0, TAXI_FARE_MAX_WON);
    return m->discount ? fare / 2 / TAXI_DISCOUNT_STEP_WON * TAXI_DISCOUNT_STEP_WON : fare;
}

int taxi_late_pct(int hour) {
    if (hour == 23 || hour == 0 || hour == 1) return 40;
    return hour == 22 || hour == 2 || hour == 3 ? 20 : 0;
}

void taxi_auto_init(taxi_auto *a) { memset(a, 0, sizeof *a); a->pct = -1; }

int taxi_auto_step(taxi_auto *a, taxi_meter *m, double now_s, int on, int pct, int city) {
    int changed = 0, want;
    if (pct >= 0) m->late_pct = pct ? pct : 40;        /* pressed by day: the higher rate, as before */
    if (!on) return 0;
    if (pct >= 0 && pct != a->pct) {
        a->pct = pct;
        want = pct > 0;
        if (m->late != want) { m->late = want; changed |= TAXI_AUTO_LATE; }
    }
    if (!city || city == a->city) a->next = 0;
    else if (!a->city) a->city = city;                 /* the first position */
    else if (city != a->next) { a->next = city; a->since_s = now_s; }
    else if (now_s - a->since_s >= TAXI_CITY_HOLD_S) { a->city = city; a->next = 0; }
    if (!a->city) return changed;
    if (m->running && !m->home) m->home = a->city;
    if (m->home == a->home && a->city == a->decided) return changed;
    a->home = m->home;
    a->decided = a->city;
    want = m->home && m->home != a->city;
    if (m->out != want) { m->out = want; changed |= TAXI_AUTO_OUT; }
    return changed;
}

static void advance_fx(taxi_meter *m, double dt) {
    if (!m->fx_active) return;
    m->fx_elapsed_s += dt;
    if (m->fx_elapsed_s >= TAXI_FX_TOTAL_S) {
        m->fx_active = 0;
        m->fx_elapsed_s = 0.0;
        m->fx_stage = TAXI_FX_STAGES - 1;
    } else {
        m->fx_stage = clampi((int)floor(m->fx_elapsed_s / TAXI_FX_TOTAL_S * TAXI_FX_STAGES), 0, TAXI_FX_STAGES - 1);
    }
}

/* The horse's pace; rate: 131 m units per second. */
static void gallop(taxi_meter *m, double rate, double dt) {
    if (m->running && rate > 0.0002) {
        double base_rate = (60.0 / 3.6) / TAXI_UNIT_DIST_M;      /* 60 km/h is normal pace */
        double eff = clampd((rate / base_rate) * (m->sport ? 1.3 : 1.0), 0.15, 12.0);
        double interval = clampd(0.100 / eff, 0.040, 0.600);   /* at most 25 sprite changes a second */
        m->frame_accum_s += dt;
        if (m->frame_accum_s >= interval) { m->frame_index = (m->frame_index + 1) % TAXI_SPRITE_FRAMES; m->frame_accum_s = 0.0; }
    } else {
        m->frame_index = 0;
        m->frame_accum_s = 0.0;
    }
}

void taxi_tick(taxi_meter *m, double speed_kmh, double dt_s, int valid) {
    double dt = finite_number(dt_s) ? maxd(0.0, dt_s) : 0.0;
    double speed = finite_number(speed_kmh) ? maxd(0.0, speed_kmh) : 0.0;
    double mult = taxi_multiplier(m);
    double visual_units = 0.0;   /* progress of this step in 131 m units, for the horse's pace */

    advance_fx(m, dt);
    if (!valid) {
        /* v1.8.2: no speed yet, or lost: nothing is charged, but the horse walks as it does at a standstill (a frozen
         * horse during a ride looked broken on the car). */
        gallop(m, mult / TAXI_UNIT_TIME_S, dt);
        return;
    }
    if (m->running) {
        double moved = (speed / 3.6) * dt;
        double prev = m->dist_m;
        int low = speed < TAXI_LOW_SPEED_KMH;
        double rate_dist = moved;
        int rate_time = 1;
        double dist_units, time_units;

        m->drive_s += dt;
        m->dist_m += moved;
        if (low) m->low_s += dt;

        if (!has_surcharge(m) && prev < TAXI_BASE_DIST_M) {
            /* Base distance: the fare stays put; whatever is left of the step beyond 1.6 km is charged normally. */
            double in_base = mind(moved, TAXI_BASE_DIST_M - prev);
            m->base_progress = mind(1.0, (prev + in_base) / TAXI_BASE_DIST_M);
            rate_dist = moved - in_base;
            rate_time = 0;
        }
        dist_units = (rate_dist / TAXI_UNIT_DIST_M) * mult;
        time_units = (rate_time && low) ? (dt / TAXI_UNIT_TIME_S) * mult : 0.0;
        m->unit_progress += dist_units + time_units;
        while (m->unit_progress >= 1.0) { m->fare_won += TAXI_UNIT_WON; m->unit_progress -= 1.0; }

        visual_units = (moved / TAXI_UNIT_DIST_M + (low ? dt / TAXI_UNIT_TIME_S : 0.0)) * mult;
    }

    gallop(m, dt > 0.0 ? visual_units / dt : 0.0, dt);
}

static unsigned fare_digit(int d, int sport) {
    unsigned base = sport ? TAXI_IMG_FARE_SPORT : TAXI_IMG_FARE_NORMAL;
    return (d >= 0 && d <= 9) ? base + (unsigned)d : base + 10u;
}
static unsigned metric_digit(int d, int sport) {
    unsigned base = sport ? TAXI_IMG_METRIC_SPORT : TAXI_IMG_METRIC_NORMAL;
    return (d >= 0 && d <= 9) ? base + (unsigned)d : base + 10u;
}
static unsigned metric_dot(int sport) { return (sport ? TAXI_IMG_METRIC_SPORT : TAXI_IMG_METRIC_NORMAL) + 11u; }
static unsigned metric_colon(int sport) { return (sport ? TAXI_IMG_METRIC_SPORT : TAXI_IMG_METRIC_NORMAL) + 12u; }

/* hh:mm:ss, up to 99:59:59. "out" holds mm:ss (five slots), "hi" the hours and their colon (three slots). */
static void clock_digits(unsigned *out, unsigned *hi, double seconds, int sport) {
    int t = (int)floor(seconds);
    int hours, mins, rem;
    if (t < 0) t = 0;
    hours = t / 3600;
    if (hours > 99) { hours = 99; t = 99 * 3600 + 59 * 60 + 59; }
    mins = (t / 60) % 60;
    rem = t % 60;
    hi[0] = metric_digit(hours >= 10 ? (hours / 10) % 10 : -1, sport);   /* 0:05:30, not 00:05:30 */
    hi[1] = metric_digit(hours % 10, sport);
    hi[2] = metric_colon(sport);
    out[0] = metric_digit(mins / 10, sport);
    out[1] = metric_digit(mins % 10, sport);
    out[2] = metric_colon(sport);
    out[3] = metric_digit(rem / 10, sport);
    out[4] = metric_digit(rem % 10, sport);
}

void taxi_snapshot_build(const taxi_meter *m, taxi_snapshot *s) {
    int sp = m->sport;
    int base_phase = !has_surcharge(m) && m->dist_m < TAXI_BASE_DIST_M;
    double mult = taxi_multiplier(m);
    double frac;
    int fare, centi, i, digits, pad;
    char text[8];
    unsigned *img = s->image;

    img[0] = sp ? TAXI_IMG_BG_SPORT : TAXI_IMG_BG_NORMAL;
    img[1] = m->running ? TAXI_IMG_BTN_DISCOUNT_DIM : m->discount ? TAXI_IMG_BTN_DISCOUNT_ON : TAXI_IMG_BTN_DISCOUNT_OFF;
    img[2] = m->late ? TAXI_IMG_BTN_LATE_ON : TAXI_IMG_BTN_LATE_OFF;
    img[3] = m->out ? TAXI_IMG_BTN_OUT_ON : TAXI_IMG_BTN_OUT_OFF;
    img[4] = sp ? TAXI_IMG_BTN_SPORT_ON : TAXI_IMG_BTN_SPORT_OFF;
    img[5] = m->running ? TAXI_IMG_BTN_RIDE_STOP : TAXI_IMG_BTN_RIDE_START;
    img[6] = sp ? TAXI_IMG_LBL_WON_SPORT : TAXI_IMG_LBL_WON_NORMAL;
    img[7] = sp ? TAXI_IMG_FOOTER_SPORT : TAXI_IMG_FOOTER_NORMAL;
    img[45] = m->running ? TAXI_IMG_BTN_RESET_DIM : TAXI_IMG_BTN_RESET;

    frac = base_phase ? m->base_progress : m->unit_progress;
    img[8] = (sp ? TAXI_IMG_GAUGE_SPORT : TAXI_IMG_GAUGE_NORMAL) + (unsigned)clampi((int)round_nearest(frac * 20.0), 0, 20);
    img[9] = m->fx_active ? (unsigned)(m->running ? TAXI_IMG_FX : TAXI_IMG_FXREST) + (unsigned)clampi(m->fx_stage, 0, TAXI_FX_STAGES - 1)
                          : !m->running ? (unsigned)(sp ? TAXI_IMG_REST_SPORT : TAXI_IMG_REST_NORMAL)   /* ride ended: the horse rests */
                          : (unsigned)(sp ? TAXI_IMG_UNICORN : TAXI_IMG_HORSE) + (unsigned)(((m->frame_index % TAXI_SPRITE_FRAMES) + TAXI_SPRITE_FRAMES) % TAXI_SPRITE_FRAMES);

    fare = taxi_shown_fare(m);
    digits = 0;
    for (i = fare; i > 0 || digits == 0; i /= 10) text[digits++] = (char)('0' + i % 10);   /* reversed */
    pad = 6 - digits;
    for (i = 0; i < 6; ++i)       /* digit 0 -> slot 37, digits 1..5 -> slots 10..14 */
        img[i < 1 ? 37 : 10 + (i - 1)] = fare_digit(i < pad ? -1 : text[digits - 1 - (i - pad)] - '0', sp);

    centi = clampi((int)floor(m->dist_m / 10.0), 0, 99999);   /* up to 999.99 km */
    img[38] = metric_digit(centi >= 10000 ? (centi / 10000) % 10 : -1, sp);
    img[15] = metric_digit(centi >= 1000 ? (centi / 1000) % 10 : -1, sp);   /* no leading zero: 1.73 km, not 01.73 */
    img[16] = metric_digit((centi / 100) % 10, sp);
    img[17] = metric_dot(sp);
    img[18] = metric_digit((centi / 10) % 10, sp);
    img[19] = metric_digit(centi % 10, sp);
    clock_digits(img + 20, img + 39, m->drive_s, sp);
    clock_digits(img + 25, img + 42, m->low_s, sp);

    s->fare_won = fare;
    s->multiplier = mult;
    s->base_phase = base_phase;
    s->remaining_m = base_phase ? (int)ceil(TAXI_BASE_DIST_M - m->dist_m)
                                : (int)ceil((1.0 - m->unit_progress) * TAXI_UNIT_DIST_M / mult);
    if (s->remaining_m < 0) s->remaining_m = 0;

    /* Text lines of the original design, assembled from pre-drawn pieces:
     * surcharge summary under the gauge, "base distance" readout under the horse (only while the base distance runs). */
    {
        int tier = !m->late ? 0 : m->late_pct == 20 ? 1 : 2;
        int rem = clampi(((s->remaining_m + TAXI_READOUT_STEP_M - 1) / TAXI_READOUT_STEP_M) * TAXI_READOUT_STEP_M, 0, 9999);
        img[30] = (m->discount ? (sp ? TAXI_IMG_SURCH_DISC_SPORT : TAXI_IMG_SURCH_DISC_NORMAL)
                               : (sp ? TAXI_IMG_SURCH_SPORT : TAXI_IMG_SURCH_NORMAL)) + (unsigned)(tier * 2 + (m->out ? 1 : 0));
        img[31] = (sp ? TAXI_IMG_NEXTLBL_SPORT : TAXI_IMG_NEXTLBL_NORMAL) + (base_phase ? 0u : 1u);
        int n = rem >= 1000 ? 4 : rem >= 100 ? 3 : rem >= 10 ? 2 : 1;      /* digits, left-aligned right behind the label */
        for (i = 0; i < 4; ++i) {
            static const int p10[4] = { 1000, 100, 10, 1 };
            unsigned v = 10u;                                                /* blank */
            if (base_phase) v = i < n ? (unsigned)((rem / p10[4 - n + i]) % 10) : i == n ? 11u : 10u;
            img[32 + i] = (sp ? TAXI_IMG_NEXTDIG_SPORT : TAXI_IMG_NEXTDIG_NORMAL) + v;
        }
        img[36] = (base_phase && n == 4) ? (sp ? TAXI_IMG_NEXTUNIT_SPORT : TAXI_IMG_NEXTUNIT_NORMAL) : TAXI_IMG_NEXTUNIT_BLANK;   /* "m" after four digits */
    }
}

void taxi_session_init(taxi_session *s) {
    memset(s, 0, sizeof *s);
    taxi_init(&s->meter);
    s->meter.running = 0;   /* v1.5: the app opens waiting; the ride button starts the meter */
    s->saved_fare = -1;
}

int taxi_session_save_due(taxi_session *s, double speed_kmh, int valid) {
    int was_moving = s->moving;
    if (!valid) return TAXI_SAVE_NONE;
    s->moving = finite_number(speed_kmh) && speed_kmh > 0.0;
    if (!s->meter.running || s->moving) return TAXI_SAVE_NONE;
    if (was_moving) return TAXI_SAVE_STOP;
    return s->meter.fare_won != s->saved_fare ? TAXI_SAVE_FARE : TAXI_SAVE_NONE;
}

void taxi_session_saved(taxi_session *s) { s->saved_fare = s->meter.fare_won; }

int taxi_speed_gate(int kph, int rpm, double *speed_kmh) {
    *speed_kmh = 0.0;
    if (kph < 0) return TAXI_GATE_NONE;
    /* v1.7.1: with the engine off the DME reports 255 (its default): that is a stopped car, not a bad sample */
    if (rpm == 0 && kph > TAXI_SPEED_MAX_KMH) return TAXI_GATE_OK;
    if (kph > TAXI_SPEED_MAX_KMH) return TAXI_GATE_BAD;      /* 255 = DME default, never a real speed here */
    if (rpm == 0) return kph > 0 ? TAXI_GATE_ENGINE_OFF : TAXI_GATE_OK;   /* engine off: the car is not driving */
    *speed_kmh = (double)kph;
    return TAXI_GATE_OK;
}

void taxi_session_resume(taxi_session *s) { s->started = 0; }

void taxi_session_tick(taxi_session *s, double now_s, double speed_kmh, int valid) {
    double dt;
    if (!s->started) { s->started = 1; s->last_tick_s = now_s; return; }
    dt = now_s - s->last_tick_s;
    s->last_tick_s = now_s;
    if (!(dt > 0.0)) return;
    if (dt > 0.5) dt = 0.5;      /* a stalled plugin thread must not book a long jump */
    taxi_tick(&s->meter, speed_kmh, dt, valid);
}

int taxi_session_changes(taxi_session *s, int force, unsigned *models, unsigned *images) {
    taxi_snapshot snap;
    int i, n = 0, changed = 0, due;
    taxi_snapshot_build(&s->meter, &snap);
    /* The four readout digits move together and at most once per TAXI_READOUT_PERIOD_S; a forced redraw and the
     * first draw always show the current values. Everything else is sent as soon as it changes. */
    for (i = 32; i < 36; ++i) if (s->shown[i] != snap.image[i]) changed = 1;
    due = force || s->shown[32] == 0u ||
          (changed && (s->last_tick_s - s->readout_s >= TAXI_READOUT_PERIOD_S || s->last_tick_s < s->readout_s));
    if (due) s->readout_s = s->last_tick_s;
    for (i = 0; i < TAXI_SLOTS; ++i) {
        int held = (i >= 32 && i < 36 && !due);
        if (!held && (force || s->shown[i] != snap.image[i])) {
            s->shown[i] = snap.image[i];
            models[n] = taxi_slot_model[i];
            images[n] = snap.image[i];
            ++n;
        }
    }
    return n;
}

int taxi_mode_sport(int mode) {
    switch (mode) {
    case TAXI_MODE_SPORT: case TAXI_MODE_SPORT_PLUS: case TAXI_MODE_SPORT_INDIVIDUAL: return 1;
    case TAXI_MODE_COMFORT: case TAXI_MODE_ECO_PRO: case TAXI_MODE_ECO_PRO_INDIVIDUAL: case TAXI_MODE_ADAPTIVE:
    case TAXI_MODE_COMFORT_PLUS: case TAXI_MODE_ECO: case TAXI_MODE_OTHER: return 0;
    default: return -1;
    }
}

const char *taxi_mode_name(int mode) {
    static const char *const names[TAXI_MODE_COUNT] = {"COMFORT", "SPORT", "SPORT PLUS", "SPORT INDIVIDUAL",
                                                       "ECO PRO", "ECO INDIVIDUAL", "ADAPTIVE", "COMFORT PLUS",
                                                       "ECO", "OTHER"};
    return mode >= 0 && mode < TAXI_MODE_COUNT ? names[mode] : "unknown";
}
