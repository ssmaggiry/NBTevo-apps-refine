/* Thin WebAssembly wrapper around the real meter core for the browser preview. */
#include "taxi_meter.h"
#include <string.h>
void *memset(void *d, int c, size_t n) { unsigned char *p = d; while (n--) *p++ = (unsigned char)c; return d; }
void *memcpy(void *d, const void *s, size_t n) { unsigned char *p = d; const unsigned char *q = s; while (n--) *p++ = *q++; return d; }
static taxi_meter M; static taxi_snapshot S;
#define EXPORT __attribute__((visibility("default")))
EXPORT void w_init(void) { taxi_init(&M); taxi_snapshot_build(&M, &S); }
EXPORT void w_tick(double kmh, double dt, int valid) { taxi_tick(&M, kmh, dt, valid); taxi_snapshot_build(&M, &S); }
EXPORT int w_action(unsigned id) { int r = taxi_action(&M, id); taxi_snapshot_build(&M, &S); return r; }
EXPORT void w_sport(int on) { taxi_set_sport(&M, on); taxi_snapshot_build(&M, &S); }
EXPORT int w_slots(void) { return TAXI_SLOTS; }
EXPORT unsigned w_model(int i) { return taxi_slot_model[i]; }
EXPORT unsigned w_image(int i) { return S.image[i]; }
EXPORT int w_fare(void) { return S.fare_won; }
EXPORT double w_mult(void) { return S.multiplier; }
EXPORT int w_remaining(void) { return S.remaining_m; }
EXPORT int w_basephase(void) { return S.base_phase; }
EXPORT int w_running(void) { return M.running; }
EXPORT double w_dist(void) { return M.dist_m; }
