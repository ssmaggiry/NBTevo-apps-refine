/* When the menu's preview picture comes back after the app was open (v1.6.4). It must not be seen while another page or app
 * slides in, so it waits MHD_PREVIEW_MS after the last page went out of sight. No timer or HMI in here: the plugin passes the
 * events and the time (ms, any steady clock) and asks when its timer rings. */
#ifndef MHD_PREVIEW_H
#define MHD_PREVIEW_H

enum { MHD_PREVIEW_MS = 700 };
typedef struct {
    unsigned seen;      /* pages in sight: bit 0 the main page, 1 the settings, 2 the engine codes */
    int waiting;
    unsigned since;
} mhd_preview;

/* 1: start the timer (MHD_PREVIEW_MS) */
static inline int mhd_preview_sight(mhd_preview *p, unsigned page, int in_sight, unsigned now_ms) {
    if (in_sight) {
        p->seen |= 1u << page;
        /* The main page in sight may be the menu's preview: only its focus says that it is open. */
        if (page) p->waiting = 0;
        return 0;
    }
    p->seen &= ~(1u << page);
    if (p->seen) return 0;
    p->waiting = 1;
    p->since = now_ms;
    return 1;
}

/* The main page has the focus (or a tile was pressed): it is open. */
static inline void mhd_preview_open(mhd_preview *p) {
    p->seen = 1u;       /* also forgets a sub page whose "out of sight" never came */
    p->waiting = 0;
}

/* The timer rang. 1: show the picture now. */
static inline int mhd_preview_due(mhd_preview *p, unsigned now_ms) {
    if (!p->waiting || now_ms - p->since + 50u < MHD_PREVIEW_MS) return 0;     /* a timer may come a little early */
    p->waiting = 0;
    return 1;
}

#endif
