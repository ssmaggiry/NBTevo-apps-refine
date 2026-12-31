/* Host helper for the TaxiMeter art/layout tools (not part of the head-unit build).
 *   taxi_sim scenario init|normal|sport   print "MODEL <model> <image>" for every updated slot after a scripted drive
 *   taxi_sim pairs                        print every "<model> <image>" the meter can ever show, plus the static ones
 *   taxi_sim play                         read "SPEED <km/h>", "RUN <s>", "ACTION <41..45>", "QUIT" from stdin
 */
#include "taxi_meter.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void run(taxi_meter *m, double kmh, double seconds) {
    int i, n = (int)(seconds * 10.0 + 0.5);
    for (i = 0; i < n; ++i) taxi_tick(m, kmh, 0.1, 1);
}

static void print_snapshot(const taxi_meter *m) {
    taxi_snapshot s;
    int i;
    taxi_snapshot_build(m, &s);
    for (i = 0; i < TAXI_SLOTS; ++i) printf("MODEL %u %u\n", taxi_slot_model[i], s.image[i]);
}

static unsigned seen[4096][2];
static unsigned seen_count = 0;
static void note(unsigned model, unsigned image) {
    unsigned i;
    for (i = 0; i < seen_count; ++i) if (seen[i][0] == model && seen[i][1] == image) return;
    if (seen_count < 4096) { seen[seen_count][0] = model; seen[seen_count][1] = image; ++seen_count; }
}
static void note_all(const taxi_meter *m) {
    taxi_snapshot s;
    int i;
    taxi_snapshot_build(m, &s);
    for (i = 0; i < TAXI_SLOTS; ++i) note(taxi_slot_model[i], s.image[i]);
}

static void pairs(void) {
    unsigned i;
    int sport, running, k, d, p;
    for (sport = 0; sport < 2; ++sport)
        for (running = 0; running < 2; ++running)
            for (k = 0; k < 8; ++k) {          /* every late / out / discount combination, late at both rates */
                taxi_meter m;
                taxi_init(&m);
                m.sport = sport; m.running = running;
                m.discount = k & 1; m.late = (k & 2) != 0; m.out = (k & 4) != 0;
                m.late_pct = 20; note_all(&m); m.late_pct = 40;
                note_all(&m);
                for (d = 0; d <= 9; ++d) {     /* every digit in every fare / distance / clock position */
                    int fares[6], p10 = 1;
                    for (p = 0; p < 6; ++p) { fares[p] = d * p10; p10 *= 10; }
                    for (p = 0; p < 6; ++p) { m.fare_won = fares[p] + d * (p > 0 ? 1 : 0); note_all(&m); }
                    m.fare_won = d * 11111; note_all(&m);
                    m.fare_won = d; note_all(&m);
                    m.dist_m = d * 111110.0; note_all(&m);
                    m.dist_m = d * 11110.0; note_all(&m);
                    m.dist_m = d * 1111.0; note_all(&m);
                    m.dist_m = d * 111.0; note_all(&m);
                    m.drive_s = d * 11.0 * 60.0 + d * 11.0; note_all(&m);
                    m.low_s = d * 11.0 * 60.0 + d * 11.0; note_all(&m);
                    m.drive_s = d * 60.0 + d; m.low_s = d * 600.0 + d * 10.0; note_all(&m);
                    m.drive_s = d * 11.0 * 3600.0; m.low_s = d * 3600.0 + d * 36000.0; note_all(&m);   /* hours */
                }
                m.dist_m = 0; m.drive_s = 0; m.low_s = 0; m.fare_won = 4800;
                for (d = 0; d <= 20; ++d) {    /* every gauge step in both phases */
                    m.base_progress = m.unit_progress = d / 20.0;
                    note_all(&m);
                    m.dist_m = 2000.0; note_all(&m); m.dist_m = 0.0;
                }
                for (d = 0; d < TAXI_SPRITE_FRAMES; ++d) { m.frame_index = d; note_all(&m); }
                m.fx_active = 1;
                for (d = 0; d < TAXI_FX_STAGES; ++d) { m.fx_stage = d; note_all(&m); }
                m.running = 0;
                for (d = 0; d < TAXI_FX_STAGES; ++d) { m.fx_stage = d; note_all(&m); }   /* lying down */
                m.running = 1;
            }
    note(TAXI_MODEL_NEXT_UNIT, TAXI_IMG_NEXTUNIT_BLANK);
    for (sport = 0; sport < 2; ++sport)       /* every digit of the "next" readout in every position */
        for (d = 0; d <= 11; ++d)
            for (p = 0; p < 4; ++p)
                note(TAXI_MODEL_NEXT_DIG0 + (unsigned)p, (sport ? TAXI_IMG_NEXTDIG_SPORT : TAXI_IMG_NEXTDIG_NORMAL) + (unsigned)d);
    for (i = 0; i < seen_count; ++i) printf("%u %u\n", seen[i][0], seen[i][1]);
    /* static labels and the transparent hit image are never changed at run time but must be in the art archive */
    printf("%u %u\n", (unsigned)TAXI_MODEL_LBL_DIST, (unsigned)TAXI_IMG_LBL_DIST);
    printf("%u %u\n", (unsigned)TAXI_MODEL_LBL_DRIVE, (unsigned)TAXI_IMG_LBL_DRIVE);
    printf("%u %u\n", (unsigned)TAXI_MODEL_LBL_LOW, (unsigned)TAXI_IMG_LBL_LOW);
    printf("%u %u\n", (unsigned)TAXI_MODEL_HIT, (unsigned)TAXI_IMG_HIT);
}

static void scenario(const char *name) {
    taxi_meter m;
    taxi_init(&m);
    if (!strcmp(name, "sport")) {
        taxi_action(&m, TAXI_ACT_SPORT);
        taxi_action(&m, TAXI_ACT_LATE);
        run(&m, 0.0, 1.0);
        run(&m, 80.0, 700.0);
    } else if (!strcmp(name, "normal")) {
        run(&m, 50.0, 840.0);
    }
    print_snapshot(&m);
    printf("MODEL %u %u\n", (unsigned)TAXI_MODEL_LBL_DIST, (unsigned)TAXI_IMG_LBL_DIST);
    printf("MODEL %u %u\n", (unsigned)TAXI_MODEL_LBL_DRIVE, (unsigned)TAXI_IMG_LBL_DRIVE);
    printf("MODEL %u %u\n", (unsigned)TAXI_MODEL_LBL_LOW, (unsigned)TAXI_IMG_LBL_LOW);
    printf("MODEL %u %u\n", (unsigned)TAXI_MODEL_HIT, (unsigned)TAXI_IMG_HIT);
}

static void play(void) {
    taxi_meter m;
    taxi_snapshot s;
    char line[128];
    double speed = 0.0;
    taxi_init(&m);
    puts("SPEED <km/h> | RUN <seconds> | ACTION <41..45> | QUIT");
    while (fgets(line, sizeof line, stdin)) {
        char cmd[16] = "";
        double v = 0.0;
        unsigned i;
        if (sscanf(line, "%15s %lf", cmd, &v) < 1) continue;
        for (i = 0; cmd[i]; ++i) cmd[i] = (char)toupper((unsigned char)cmd[i]);
        if (!strcmp(cmd, "QUIT")) break;
        if (!strcmp(cmd, "SPEED")) speed = v;
        else if (!strcmp(cmd, "RUN")) run(&m, speed, v);
        else if (!strcmp(cmd, "ACTION")) taxi_action(&m, (unsigned)v);
        taxi_snapshot_build(&m, &s);
        printf("fare=%d x%.2f dist=%.0fm drive=%.0fs low=%.0fs next=%dm base=%d run=%d sport=%d\n", s.fare_won,
               s.multiplier, m.dist_m, m.drive_s, m.low_s, s.remaining_m, s.base_phase, m.running, m.sport);
    }
}

int main(int argc, char **argv) {
    if (argc >= 3 && !strcmp(argv[1], "scenario")) { scenario(argv[2]); return 0; }
    if (argc >= 2 && !strcmp(argv[1], "pairs")) { pairs(); return 0; }
    if (argc >= 2 && !strcmp(argv[1], "play")) { play(); return 0; }
    fprintf(stderr, "usage: taxi_sim scenario init|normal|sport | pairs | play\n");
    return 2;
}
