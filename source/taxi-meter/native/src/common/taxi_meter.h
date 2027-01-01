#ifndef TAXI_METER_H
#define TAXI_METER_H
/* TaxiMeter fare/state core. Plain C99, no allocation, no OS or head-unit dependency:
 * it builds with the same flags as the other cores (-std=c99 -Wall -Wextra -Werror) and runs on the host tests. */

#ifdef __cplusplus
extern "C" {
#endif

/* raAction ids sent by the on-screen buttons (see TaxiMeter.xml). v1.8.0: the reset button (67) next to the ride
 * button; v1.9.0: 할인 (41) where 야간 was, 리셋 후 시작. */
enum { TAXI_ACT_DISCOUNT = 41, TAXI_ACT_LATE = 42, TAXI_ACT_OUT = 43, TAXI_ACT_SPORT = 44, TAXI_ACT_RIDE = 45,
       TAXI_ACT_RESET = 67 };

/* Settings page (OPTIONS > 설정): hmiAction 46 opens state 101; its checkboxes raise 48 and 49 (v1.9.1: 47 and 69,
 * the drive mode link and the automatic surcharges, are gone: both are always on).
 * Checkboxes follow CarPlay Advanced's menu (raAction + raBoolModel, the plugin sets the tick itself). */
enum { TAXI_ACT_SETTINGS = 46, TAXI_ACT_COPY_LOGS = 48, TAXI_ACT_UPDATE = 49,
       TAXI_STATE_SETTINGS = 101,
       TAXI_ACT_NOTICE = 68, TAXI_STATE_NOTICE = 111 };   /* v1.8.1: 유상 운송 금지 안내, a page with one picture */
enum { TAXI_TEXT_BLANK = 91,       /* v1.9.1: an empty row under the message line */
       TAXI_BOOL_COPY_LOGS = 92, TAXI_TEXT_STATUS = 93, TAXI_BOOL_UPDATE = 94,
       TAXI_TEXT_VERSION = 99,     /* the last line of the settings page */
       TAXI_MODEL_NOTICE = 111 };  /* the picture of the notice page (v1.8.1; 110 was the hint line, gone) */

/* imageIdModel ids used by TaxiMeter.xml. */
enum {
    TAXI_MODEL_BG = 50, TAXI_MODEL_BTN_DISCOUNT = 51, TAXI_MODEL_BTN_LATE = 52, TAXI_MODEL_BTN_OUT = 53,
    TAXI_MODEL_BTN_SPORT = 54, TAXI_MODEL_BTN_RIDE = 55, TAXI_MODEL_LBL_WON = 56,
    TAXI_MODEL_LBL_DIST = 57, TAXI_MODEL_LBL_DRIVE = 58, TAXI_MODEL_LBL_LOW = 59,
    TAXI_MODEL_FOOTER = 60, TAXI_MODEL_GAUGE = 61, TAXI_MODEL_SPRITE = 62,
    TAXI_MODEL_SURCH = 63, TAXI_MODEL_NEXT_LBL = 64, TAXI_MODEL_NEXT_UNIT = 65,
    TAXI_MODEL_BTN_RESET = 66,                        /* v1.8.0 */
    TAXI_MODEL_FARE0 = 70, TAXI_MODEL_DIST0 = 75, TAXI_MODEL_DRIVE0 = 80, TAXI_MODEL_LOW0 = 85,
    TAXI_MODEL_HIT = 90, TAXI_MODEL_NEXT_DIG0 = 95,   /* 95..98 */
    TAXI_MODEL_FARE_HI0 = 100,                        /* the leftmost of the six fare digits (the other five are FARE0..4) */
    TAXI_MODEL_DIST_HI = 102,                         /* hundreds digit of the distance (up to 999.99 km) */
    TAXI_MODEL_COVER = 112,                           /* the menu's preview over the page, see tools/make_cover.py */
    TAXI_MODEL_DRIVE_HI0 = 103, TAXI_MODEL_LOW_HI0 = 106   /* 103..105 / 106..108: hours tens, hours ones, colon of the h:mm:ss clocks */
};

/* Image database ids. Offsets are the art file numbers (58000 + offset in the source zip); the database ids
 * are shifted to 60000+ so they cannot collide with WarmDeck (58100-58150) or any other packaged app. */
enum { TAXI_IMG_BASE = 60000 };
enum {
    TAXI_IMG_BG_NORMAL = TAXI_IMG_BASE + 0, TAXI_IMG_BG_SPORT = TAXI_IMG_BASE + 1,
    TAXI_IMG_BTN_DISCOUNT_OFF = TAXI_IMG_BASE + 10, TAXI_IMG_BTN_DISCOUNT_ON = TAXI_IMG_BASE + 11,
    TAXI_IMG_BTN_LATE_OFF = TAXI_IMG_BASE + 12, TAXI_IMG_BTN_LATE_ON = TAXI_IMG_BASE + 13,
    TAXI_IMG_BTN_OUT_OFF = TAXI_IMG_BASE + 14, TAXI_IMG_BTN_OUT_ON = TAXI_IMG_BASE + 15,
    TAXI_IMG_BTN_SPORT_OFF = TAXI_IMG_BASE + 16, TAXI_IMG_BTN_SPORT_ON = TAXI_IMG_BASE + 17,
    TAXI_IMG_BTN_DISCOUNT_DIM = TAXI_IMG_BASE + 18,   /* v1.9.1: during a ride; drawn by the layout tool */
    TAXI_IMG_BTN_RIDE_STOP = TAXI_IMG_BASE + 20, TAXI_IMG_BTN_RIDE_START = TAXI_IMG_BASE + 21,
    TAXI_IMG_BTN_RESET = TAXI_IMG_BASE + 22, TAXI_IMG_BTN_RESET_DIM = TAXI_IMG_BASE + 23,   /* v1.8.0: drawn by the layout tool, not in the art */
    TAXI_IMG_LBL_WON_NORMAL = TAXI_IMG_BASE + 30, TAXI_IMG_LBL_WON_SPORT = TAXI_IMG_BASE + 31,
    TAXI_IMG_LBL_DIST = TAXI_IMG_BASE + 32, TAXI_IMG_LBL_DRIVE = TAXI_IMG_BASE + 33, TAXI_IMG_LBL_LOW = TAXI_IMG_BASE + 34,
    TAXI_IMG_FOOTER_NORMAL = TAXI_IMG_BASE + 40, TAXI_IMG_FOOTER_SPORT = TAXI_IMG_BASE + 41,
    TAXI_IMG_FARE_NORMAL = TAXI_IMG_BASE + 100, TAXI_IMG_FARE_SPORT = TAXI_IMG_BASE + 120,   /* +0..9, +10 blank, +11 "m" right after the last digit */
    TAXI_IMG_METRIC_NORMAL = TAXI_IMG_BASE + 200, TAXI_IMG_METRIC_SPORT = TAXI_IMG_BASE + 220, /* +0..9, +10 blank, +11 '.', +12 ':' */
    TAXI_IMG_GAUGE_NORMAL = TAXI_IMG_BASE + 300, TAXI_IMG_GAUGE_SPORT = TAXI_IMG_BASE + 330,  /* +0..20 */
    TAXI_IMG_HORSE = TAXI_IMG_BASE + 400, TAXI_IMG_UNICORN = TAXI_IMG_BASE + 410,             /* +0..TAXI_SPRITE_FRAMES-1 */
    TAXI_IMG_REST_NORMAL = TAXI_IMG_BASE + 408, TAXI_IMG_REST_SPORT = TAXI_IMG_BASE + 418,    /* resting horse while the ride is ended */
    TAXI_IMG_FX = TAXI_IMG_BASE + 420,                                                         /* +0..TAXI_FX_STAGES-1 */
    TAXI_IMG_FXREST = TAXI_IMG_BASE + 430,                                                     /* same transformation, lying down (ride ended) */
    TAXI_IMG_SURCH_NORMAL = TAXI_IMG_BASE + 500, TAXI_IMG_SURCH_SPORT = TAXI_IMG_BASE + 510,   /* +0..5: tier*2 + out, tier 0 none / 1 late 20 % / 2 late 40 % */
    TAXI_IMG_SURCH_DISC_NORMAL = TAXI_IMG_BASE + 590, TAXI_IMG_SURCH_DISC_SPORT = TAXI_IMG_BASE + 600,   /* v1.9.0: the same with 할인 */
    TAXI_IMG_NEXTLBL_NORMAL = TAXI_IMG_BASE + 520, TAXI_IMG_NEXTLBL_SPORT = TAXI_IMG_BASE + 522, /* +0 base distance, +1 blank (the "next 100 won" readout was dropped) */
    TAXI_IMG_NEXTDIG_NORMAL = TAXI_IMG_BASE + 530, TAXI_IMG_NEXTDIG_SPORT = TAXI_IMG_BASE + 545, /* +0..9, +10 blank */
    TAXI_IMG_NEXTUNIT_NORMAL = TAXI_IMG_BASE + 560, TAXI_IMG_NEXTUNIT_SPORT = TAXI_IMG_BASE + 561,
    TAXI_IMG_NEXTUNIT_BLANK = TAXI_IMG_BASE + 562,   /* the readout is shown only while the base distance runs: afterwards label +1, digits +10, this */
    TAXI_IMG_NOTICE = TAXI_IMG_BASE + 570,           /* v1.8.1: the notice page, drawn by the layout tool */
    TAXI_IMG_COVER = TAXI_IMG_BASE + 580,
    TAXI_IMG_HIT = TAXI_IMG_BASE + 900                                                         /* 1x1 transparent */
};

/* Tariff. */
#define TAXI_BASE_FARE_WON 4800
#define TAXI_FARE_MAX_WON 999999     /* six fare digits */
#define TAXI_BASE_DIST_M 1600.0
#define TAXI_UNIT_DIST_M 131.0
#define TAXI_UNIT_WON 100
#define TAXI_LOW_SPEED_KMH 15.72
#define TAXI_UNIT_TIME_S 30.0
#define TAXI_FX_TOTAL_S 0.90
#define TAXI_FX_STAGES 8            /* images of the sports+ transformation (TAXI_IMG_FX + 0..7) */
#define TAXI_SPRITE_FRAMES 8        /* frames of the galloping horse / unicorn (images +0..7) */
#define TAXI_READOUT_STEP_M 10      /* the "next ... m" readout counts in 10 m steps (rounded up) */
#define TAXI_READOUT_PERIOD_S 0.25  /* and is redrawn at most 4 times a second */

#define TAXI_DISCOUNT_STEP_WON 1000 /* 할인: half the fare, nothing under 1,000 won (the owner, 2027-01-01) */

typedef struct {
    int running, late, out, sport;
    int late_pct;           /* v1.9.0: 심야 is 20 or 40 %, by the clock (taxi_late_pct) */
    int discount;           /* v1.9.0: 할인: only what is shown, fare_won stays the full fare; v1.9.1: never while running */
    int home;               /* v1.9.0: the city the ride began in (taxi_city_at), 0 not known */
    int fare_won;
    double dist_m, drive_s, low_s;
    double base_progress;   /* 0..1 through the 1.6 km base distance, for the gauge */
    double unit_progress;   /* 0..1 towards the next 100 won */
    int frame_index;
    double frame_accum_s;
    int fx_active;
    double fx_elapsed_s;
    int fx_stage;
} taxi_meter;

/* Everything the screen shows, as one image id per slot. taxi_slot_model[i] is the RHMI model for slot i. */
enum { TAXI_SLOTS = 46 };
extern const unsigned taxi_slot_model[TAXI_SLOTS];

typedef struct {
    unsigned image[TAXI_SLOTS];
    int fare_won;           /* as shown: with the discount */
    double multiplier;
    int remaining_m;
    int base_phase;
} taxi_snapshot;

/* Driving Experience Control. v1.7.0: read from MOST 05.00 fkt CF0 (first byte, see taxi_mode_from_cf0 and
 * docs/MOST_signals.md); TAXI_MODE_UNKNOWN while there is no signal.
 * 드라이브 모드 연동: the SPORT family switches the sports+ surcharge on, every other mode (OTHER included: a value
 * never seen on the car) switches it off; an unknown mode leaves the sports+ button in charge. */
enum taxi_drive_mode { TAXI_MODE_UNKNOWN = -1, TAXI_MODE_COMFORT = 0, TAXI_MODE_SPORT = 1, TAXI_MODE_SPORT_PLUS = 2,
                       TAXI_MODE_SPORT_INDIVIDUAL = 3, TAXI_MODE_ECO_PRO = 4, TAXI_MODE_ECO_PRO_INDIVIDUAL = 5,
                       TAXI_MODE_ADAPTIVE = 6, TAXI_MODE_COMFORT_PLUS = 7, TAXI_MODE_ECO = 8, TAXI_MODE_OTHER = 9,
                       TAXI_MODE_COUNT = 10 };
/* CF0 first byte -> mode (the second byte is 01 while the mode changes, 00 once it is set).
 * 01 SPORT, 02 SPORT+, 03 SPORT INDIVIDUAL, 04 COMFORT, 05 COMFORT+, (06 COMFORT INDIVIDUAL: not on this car),
 * 07 ECO PRO, 08 ECO, 09 ECO INDIVIDUAL (v1.7.1: 07/08 were swapped, fixed from the car marks and the cluster),
 * 0A ADAPTIVE (v1.7.2: confirmed on the car). 00 / FF (no data) and any value never seen: OTHER (sports+ off; the
 * plugin logs the raw value once). */
static inline int taxi_mode_from_cf0(int value) {
    switch (value) {
    case 0x01: return TAXI_MODE_SPORT;
    case 0x02: return TAXI_MODE_SPORT_PLUS;
    case 0x03: return TAXI_MODE_SPORT_INDIVIDUAL;
    case 0x04: return TAXI_MODE_COMFORT;
    case 0x05: return TAXI_MODE_COMFORT_PLUS;
    case 0x07: return TAXI_MODE_ECO_PRO;
    case 0x08: return TAXI_MODE_ECO;
    case 0x09: return TAXI_MODE_ECO_PRO_INDIVIDUAL;
    case 0x0a: return TAXI_MODE_ADAPTIVE;
    default: return value < 0 ? TAXI_MODE_UNKNOWN : TAXI_MODE_OTHER;
    }
}
/* v1.8.5: the drive mode as the HMI's Car Data Service gives it (driving.mode35up): JSON in 16-bit characters,
 * {"mode":4}, with CF0's numbers (seen on the car, 2026-12-22 and 27). -1: no mode in it ({"error":401}), or over 255. */
static inline int taxi_cds_mode(const unsigned short *s) {
    static const char key[] = "\"mode\"";
    int i, k, v;
    for (i = 0; s && s[i] && i < 200; ++i) {
        for (k = 0; key[k] && s[i + k] == (unsigned short)key[k]; ++k) {}
        if (key[k]) continue;
        i += k;
        while (s[i] == ' ' || s[i] == ':') ++i;
        if (s[i] < '0' || s[i] > '9') return -1;
        for (v = 0; s[i] >= '0' && s[i] <= '9'; ++i) { v = v * 10 + (s[i] - '0'); if (v > 255) return -1; }
        return v;
    }
    return -1;
}
/* v1.8.5: the first number after the first ':' of a CDS value ({"RPMSpeed":662}), in tenths; -1 for none, an error or a
 * negative one. */
static inline long taxi_cds_tenths(const unsigned short *s) {
    static const char bad[] = "error";
    int i, k, at = -1;
    long v = 0;
    for (i = 0; s && s[i] && i < 200; ++i) {
        for (k = 0; bad[k] && s[i + k] == (unsigned short)bad[k]; ++k) {}
        if (!bad[k]) return -1;
        if (at < 0 && s[i] == ':') at = i + 1;
    }
    if (at < 0) return -1;
    while (s[at] == ' ' || s[at] == '"') ++at;
    if (s[at] < '0' || s[at] > '9') return -1;
    for (; s[at] >= '0' && s[at] <= '9'; ++at) { v = v * 10 + (s[at] - '0'); if (v > 100000) return -1; }
    v *= 10;
    if (s[at] == '.' && s[at + 1] >= '0' && s[at + 1] <= '9') v += s[at + 1] - '0';
    return v;
}
int taxi_mode_sport(int mode);              /* 1 surcharge on, 0 off, -1 unknown (leave it to the button) */
const char *taxi_mode_name(int mode);

void taxi_init(taxi_meter *m);
void taxi_reset_ride(taxi_meter *m);
/* 1 if the id is one of the screen buttons (41..45, 67). v1.8.0: 운행 시작 continues the fare on screen (it no longer
 * starts from 4,800 won). v1.9.0: 리셋 후 시작 sets the base fare again and starts; only while the ride is ended.
 * v1.9.1: 할인 settles an ended ride: nothing happens during a ride, and both ways of starting take it off. */
int taxi_action(taxi_meter *m, unsigned action_id);
void taxi_set_sport(taxi_meter *m, int on);
int taxi_shown_fare(const taxi_meter *m);

/* v1.9.0: the automatic surcharges. 심야 by Seoul's tariff: 22-23 and 02-04 h 20 %, 23-02 h 40 %, else 0. */
int taxi_late_pct(int hour);
#define TAXI_CITY_HOLD_S 10.0        /* over the border this long before 시외 changes: no flicker along it */
typedef struct {
    int pct;                /* the rate last applied, -1 none yet */
    int city;               /* the city of now, once held (0: no position yet) */
    int decided, home;      /* the city and the ride's own that 시외 was last decided from */
    int next;               /* another city, not held long enough yet (0: none) */
    double since_s;
} taxi_auto;
enum { TAXI_AUTO_LATE = 1, TAXI_AUTO_OUT = 2 };
void taxi_auto_init(taxi_auto *a);   /* also when it is switched on: everything is decided anew */
/* pct: taxi_late_pct of now, -1 while the clock is not set. city: 0 while there is no position (then 시외 stays). The
 * buttons still work: what is pressed stays until the hours or the city change again. on == 0: only the rate follows the
 * clock. Returns which of the two it switched. */
int taxi_auto_step(taxi_auto *a, taxi_meter *m, double now_s, int on, int pct, int city);
double taxi_multiplier(const taxi_meter *m);
/* valid == 0: no usable speed this step (link lost). The meter pauses (no distance, time or fare) but the
 * transform animation still finishes. */
void taxi_tick(taxi_meter *m, double speed_kmh, double dt_s, int valid);
void taxi_snapshot_build(const taxi_meter *m, taxi_snapshot *out);

/* Glue used by the plugin: remembers the time of the last step and what is already on the screen. */
typedef struct {
    taxi_meter meter;
    double last_tick_s;
    int started;
    unsigned shown[TAXI_SLOTS];
    double readout_s;          /* time of the last update of the "next" readout digits */
    int moving;                /* v1.8.0: the last valid speed was above 0 */
    int saved_fare;            /* v1.8.0: the fare at the last save (-1: none yet) */
} taxi_session;

void taxi_session_init(taxi_session *s);                  /* opens with the ride ended (waiting) */

/* v1.8.0: the ride survives a power-off. The fare, distance, times, progress and surcharge buttons are kept as a few
 * "key value" lines in the settings folder (the plugin writes them, see taxi_data_write in taxi_log.h). The ride
 * comes back ended (waiting); 운행 시작 continues from it. */
enum { TAXI_RIDE_TEXT_MAX = 256 };
int taxi_ride_format(const taxi_meter *m, char *buf, unsigned size);   /* length, or -1 if it does not fit */
int taxi_ride_parse(taxi_meter *m, const char *text);                  /* 1 restored; 0 unreadable, m untouched */
/* v1.8.3: sports+ is not taken over from the last drive: the car may have started in
 * another mode, and the unicorn stood there until the first mode came in and turned it into the horse. No effect plays. */
void taxi_ride_forget_sport(taxi_meter *m);
/* While a ride runs: whether it should be saved now. TAXI_SAVE_STOP when the car comes to a stop (speed 0 after
 * moving), TAXI_SAVE_FARE while it stands and the fare has gone up since the last save (waiting time), 0 otherwise:
 * never while it drives. valid: as for taxi_tick. taxi_session_saved marks the fare on screen as saved (call it after
 * any save). */
enum { TAXI_SAVE_NONE = 0, TAXI_SAVE_FARE = 1, TAXI_SAVE_STOP = 2 };
int taxi_session_save_due(taxi_session *s, double speed_kmh, int valid);
void taxi_session_saved(taxi_session *s);

/* What the DME's answers are worth (v1.5). kph -1 = no speed; rpm -1 = engine speed unknown (then the speed
 * is trusted as before). The meter counts only with TAXI_GATE_OK or TAXI_GATE_ENGINE_OFF (speed forced to 0:
 * waiting time runs, no distance); TAXI_GATE_BAD and TAXI_GATE_NONE pause it like a lost link. */
#define TAXI_SPEED_MAX_KMH 250
enum taxi_gate { TAXI_GATE_OK = 0, TAXI_GATE_ENGINE_OFF = 1, TAXI_GATE_BAD = 2, TAXI_GATE_NONE = 3 };
int taxi_speed_gate(int kph, int rpm, double *speed_kmh);
void taxi_session_resume(taxi_session *s);               /* call when the screen becomes visible again */
void taxi_session_tick(taxi_session *s, double now_s, double speed_kmh, int valid);
/* Fills models/images with the slots that differ from what was last reported (all of them if force) and
 * returns how many. Marks them as shown. */
int taxi_session_changes(taxi_session *s, int force, unsigned *models, unsigned *images);

#ifdef __cplusplus
}
#endif
#endif
