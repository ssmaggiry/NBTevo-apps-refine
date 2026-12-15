/* Read-only MOST property watch (taxi meter v1.6.2); see most_watch.h. */
#define _POSIX_C_SOURCE 200809L
#include <pthread.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "most_watch.h"
#include "dsi_abi.h"
#include "dsi_client.h"

#define MW_ROLE      "MOSTSubSystem"
#define MW_OP_GET    0x1
#define MW_WAIT_MS   5000

void mw_table_init(struct mw_table *t, uint8_t fblock, uint8_t inst, const uint16_t *fkts, int n)
{
    int i;
    memset(t, 0, sizeof *t);
    t->fblock = fblock;
    t->inst = inst;
    t->n = n < MOST_WATCH_MAX_FKT ? n : MOST_WATCH_MAX_FKT;
    for (i = 0; i < t->n; ++i) t->slot[i].fkt = fkts[i];
}

int mw_table_note(struct mw_table *t, uint16_t fkt, uint8_t op, const uint8_t *p, size_t n, char *out, size_t out_size)
{
    int i;
    size_t keep = n < MOST_WATCH_BYTES ? n : MOST_WATCH_BYTES, k, at;
    struct mw_slot *s = 0;
    for (i = 0; i < t->n; ++i)
        if (t->slot[i].fkt == fkt) { s = &t->slot[i]; break; }
    if (!s) return 0;
    if (s->seen && s->op == op && s->len == n && !memcmp(s->data, p, keep)) return 0;
    s->seen = 1;
    s->op = op;
    s->len = n;
    if (keep) memcpy(s->data, p, keep);
    at = (size_t)snprintf(out, out_size, "MOST %02X.%02X fkt=%03X op=%X len=%u p=", t->fblock, t->inst, fkt, op,
                          (unsigned)n);
    for (k = 0; k < keep && at + 3 < out_size; ++k) at += (size_t)snprintf(out + at, out_size - at, "%02x", p[k]);
    if (keep < n && at + 4 < out_size) snprintf(out + at, out_size - at, "...");
    return 1;
}

/* ------------------------------------------------------------------------------------------- the client */
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static struct mw_table table;
static int have_client, have_target, gone, replies;
static void (*log_fn)(const char *line);
static void (*value_fn)(uint16_t fkt, const uint8_t *p, size_t n);

static void h_connected(void *u) { (void)u; }
static void h_disconnected(void *u) { (void)u; pthread_mutex_lock(&mu); have_client = have_target = 0; gone = 1; pthread_mutex_unlock(&mu); }
static void h_client(void *u, uint32_t c, uint16_t d) { (void)u; (void)c; (void)d; pthread_mutex_lock(&mu); have_client = 1; pthread_mutex_unlock(&mu); }
static void h_registry(void *u, const uint16_t *pairs, int n) { (void)u; (void)pairs; (void)n; }
static void h_up(void *u, uint16_t d) { (void)u; (void)d; pthread_mutex_lock(&mu); have_target = 1; pthread_mutex_unlock(&mu); }
static void h_down(void *u) { (void)u; pthread_mutex_lock(&mu); have_target = 0; pthread_mutex_unlock(&mu); }
static void h_report(void *u, uint16_t fkt, uint8_t op, const uint8_t *p, size_t n)
{
    char line[160];
    int changed;
    (void)u;
    pthread_mutex_lock(&mu);
    changed = mw_table_note(&table, fkt, op, p, n, line, sizeof line);
    if (op == 0xC) ++replies;
    pthread_mutex_unlock(&mu);
    if (changed && log_fn) log_fn(line);
    if (changed && op == 0xC && value_fn) value_fn(fkt, p, n);
}

static void *run_dsi(void *arg)
{
    static const dsi_handlers_t h = { h_connected, h_disconnected, h_client, h_registry, h_up, h_down, h_report };
    (void)arg;
    dsi_client_run(MW_ROLE, &h, 0);
    pthread_mutex_lock(&mu);
    gone = 1;
    pthread_mutex_unlock(&mu);
    return 0;
}

static void nap(unsigned ms) { struct timespec t; t.tv_sec = ms / 1000; t.tv_nsec = (long)(ms % 1000) * 1000000L; nanosleep(&t, 0); }

void most_watch_run(uint8_t fblock, uint8_t inst, const uint16_t *fkts, int n, unsigned interval_ms,
                    void (*log)(const char *line), void (*state)(int st),
                    void (*value)(uint16_t fkt, const uint8_t *p, size_t n), const volatile sig_atomic_t *running)
{
    const pid_t parent = getppid();
    pthread_t thr;
    char text[96];
    int i, st = 0, waited, up;
    log_fn = log;
    value_fn = value;
    mw_table_init(&table, fblock, inst, fkts, n);
#define SET_STATE(s) do { if (st != (s)) { st = (s); if (state) state(st); } } while (0)
    SET_STATE(MW_CONNECTING);
    if (most_dsi_bind() != 0) {
        snprintf(text, sizeof text, "most watch %02X.%02X: no DSI library", fblock, inst);
        if (log) log(text);
        SET_STATE(MW_NO_ACCESS);
        while (*running && getppid() == parent) nap(500);
        return;
    }
    dsi_client_set_name("taximeter-watch");
    dsi_client_set_target((uint16_t)(fblock << 8 | inst), fblock, inst);
    if (pthread_create(&thr, 0, run_dsi, 0) != 0) { SET_STATE(MW_NO_ACCESS); return; }
    for (waited = 0; waited < MW_WAIT_MS && *running; waited += 100) {
        pthread_mutex_lock(&mu); up = have_client || gone; pthread_mutex_unlock(&mu);
        if (up) break;
        nap(100);
    }
    pthread_mutex_lock(&mu); up = have_client; pthread_mutex_unlock(&mu);
    if (up) dsi_register_target();
    for (waited = 0; up && waited < MW_WAIT_MS && *running; waited += 100) {
        int t;
        pthread_mutex_lock(&mu); t = have_target || gone; pthread_mutex_unlock(&mu);
        if (t) break;
        nap(100);
    }
    pthread_mutex_lock(&mu); up = have_target; pthread_mutex_unlock(&mu);
    snprintf(text, sizeof text, "most watch %02X.%02X: %s (Get every %u ms on %d properties)", fblock, inst,
             up ? "target up" : "target not reached", interval_ms, table.n);
    if (log) log(text);
    if (!up) SET_STATE(MW_NO_ACCESS);
    while (*running && getppid() == parent) {
        int got, alive;
        pthread_mutex_lock(&mu); alive = have_target && !gone; got = replies; pthread_mutex_unlock(&mu);
        if (alive) {
            SET_STATE(got ? MW_UP_REPLIES : MW_UP_SILENT);
            for (i = 0; i < table.n && *running; ++i) {
                dsi_send_fn(fblock, inst, table.slot[i].fkt, MW_OP_GET, 0, 0);
                nap(20);
            }
        } else if (st != MW_NO_ACCESS) {
            SET_STATE(MW_NO_ACCESS);
            snprintf(text, sizeof text, "most watch %02X.%02X: target lost", fblock, inst);
            if (log) log(text);
        }
        nap(interval_ms);
    }
#undef SET_STATE
    dsi_unregister_target();
    dsi_unregister_client();
    dsi_client_stop();
}
