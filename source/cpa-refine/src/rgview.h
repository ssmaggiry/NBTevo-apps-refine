/* rgview.h — the iPhone's current route guidance as librghook.so (src/rghook.c, C) hands it to its KOMBI sender
   (src/rgkombi.cpp, kombi.h): the same fields hud.h reads from the routeguidance file, taken under rghook's lock. */
#ifndef RGVIEW_H
#define RGVIEW_H

#ifdef __cplusplus
extern "C" {
#endif

struct rg_lane { unsigned status, na; int hl, ang[4]; };   /* status 0 not good, 1 good, 2 preferred; hl 1000 = none */
struct rg_view {
  int active, hold;              /* a maneuver on an active route (route state 1, 5, 6); Loading / Locating (3, 4): keep the last */
  unsigned index, type, side;    /* maneuver index, iAP2 maneuver type, driving side (1 = left-hand traffic) */
  int angle;                     /* exit angle, positive = right */
  unsigned dist, units;          /* metres to the maneuver, iAP2 units of the iPhone's text (0 km, 1 mi, 2 m, 3 yd, 4 ft) */
  char dist_s[32], road[128];    /* the iPhone's distance text ("450 m"), the maneuver's road (else the current road) */
  unsigned char roadfb;          /* 1 = road is the current road (the maneuver names none): it changes as the car drives */
  char exitno[16];               /* the maneuver's exit number (ExitInfo, else "Take exit 23B" -> "23B"), "" = none */
  unsigned nl;                   /* lanes the iPhone shows now, left to right */
  struct rg_lane lanes[8];
  unsigned rs;                   /* the route state as the iPhone sent it (0 none, 1 set, 2 arrived, 3 loading, 4 locating, 5 rerouting,
                                    6 proceed to route) */
  unsigned known;                /* 1 = the current maneuver's own data (0x5202) arrived */
  unsigned lane_index;           /* the iPhone's current lane guidance index */
  unsigned transition_pending, transition_age, transition_ready; /* B3-B3 evidence */
  unsigned lp_generation;        /* LP-08: nonzero only for current explicitly referenced, freshly received lane set */
  unsigned fr_update_seq, fr_update_ms; /* FR-01: complete active distance update, independent of debug logging */
  unsigned lane_epoch;           /* v1.9.01 G series (Ethernet only): bumped at a reroute / arrival / ended route (rghook.c kl) */
};

enum { CC_LANE, CC_MAN, CC_FEED, CC_WORKER, CC_HOLD, CC_AWAY, CC_GRAPH, CC_WITHIN, CC_D1, CC_D2, CC_TRACE, CC_B3, CC_FALLBACK, CC_DEBUG, CC_COUNT };
static const unsigned cc_default[CC_COUNT] = {7,4,120,120,600,250,5000,0,50000,8000,256,1,1,2}; /* CPA Refine 1.1.0: D1 12000 -> 50000, D2 2000 -> 8000 (a whole drive) */
#ifdef G30_CC
unsigned rg_g30_value(unsigned i);
int rg_g30_profile_valid(void);
#else
static inline unsigned rg_g30_value(unsigned i) { return cc_default[i]; }
static inline int rg_g30_profile_valid(void) { return 0; }
#endif

/* Keep v1.9.03 timeout policy; no return to the historical 50-second blank. */
enum rg_transition_action { RG_TRANS_PASS, RG_TRANS_WAIT, RG_TRANS_CLEAR, RG_TRANS_LATE };
static inline int rg_transition_decide(const struct rg_view *v, int shown, unsigned index, unsigned epoch) {
  if (!v->active || v->rs != 1 || !v->transition_pending || v->transition_ready ||
      (shown && (v->index == index || v->lane_epoch != epoch))) return RG_TRANS_PASS;
  return v->transition_age >= rg_g30_value(CC_HOLD) ? RG_TRANS_LATE : RG_TRANS_WAIT;
}
int rg_view_get(struct rg_view *v);                        /* rghook.c: 1 = guidance state filled in, 0 = none yet */
int rg_file_read(const char *path, char *buf, unsigned cap); /* rghook.c: bytes read (NUL-terminated), -1 = no file */
int rg_file_write(const char *path, const char *text);     /* rghook.c: 0 ok */
void rg_file_unlink(const char *path);
long rg_fd_read(int fd, void *buf, unsigned n);            /* rghook.c: libc's read() (this library's own read() is the hook) */
void rg_log_line(const char *s);                           /* rghook.c: one line to rghook.log */
int rg_lower_priority(int max);                            /* rghook.c: the calling thread's priority to at most max; the old one */
int rg_debug_log(void);                                    /* rghook.c: 1 = switch debug_log set (per-event lines), read once */
int rg_g_series(void);                                     /* rghook.c v1.9.01: 1 = menu car type "BMW G series" (switch kombi_g) */
void rg_kombi_invalidate_lanes(void);                      /* rghook.c v1.9.01 G series: a route ended after its grace period */
/* CPA Refine 1.3.2_Test: the now-playing state for the HUD widget (rghook.c rg_np_get; 1 = a song is known). pos was the position
   at pos_at (rg_now_ms / CLOCK_MONOTONIC ms); status 1 = playing; art_id the song's cover transfer id, cover_id the one in
   /dev/shmem/carplaymenu-cover.img (-1 none), cover_seq counts the pictures written there;
   1.3.4_Test: cover / cover2 the numbers of this song's first / second picture (carplaymenu-cover.img / cover2.img), -1 none */
struct rg_np { char title[128], artist[128]; unsigned dur, pos, pos_at, pos_known, status, cover_seq, seq; int art_id, cover_id;
               int cover, cover2; };
int rg_np_get(struct rg_np *o);
int rg_song(char *title, char *artist, unsigned cap, unsigned *seq); /* rghook.c v1.8.03: the song now playing (title, artist) and
                                                           its change count (not the session's first song); 1 = one known */
void rgk_kick(void);                                       /* rgkombi.cpp: guidance arrived; starts the KOMBI worker once */
void rgh_kick(void);                                       /* rghud.cpp: guidance arrived; starts the MOST HUD drawing once */
/* rghook.c (KOMBI / MOST variants): once per mm-ipod, a watcher that outlives it and, when its pid has ended, runs libcpprobe.so with
   CPM_CLEAR=<pid>: an arrow it left on the KOMBI or the MOST HUDTerminal (markers below, holding that pid) is cleared */
void rg_watch_once(void);
#define RG_KOMBI_MARKER "/dev/shmem/carplaymenu-kombi.shown"
#define RG_MOST_MARKER "/dev/shmem/carplaymenu-most.shown"

#ifdef __cplusplus
}
#endif

#endif
