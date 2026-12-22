#ifndef TAXI_FRAME_H
#define TAXI_FRAME_H
/* TaxiMeter worker -> plugin, once a second on TAXI_DRIVE_PORT. Sent every cycle, also when the
 * read failed, so the plugin can log why the speed is missing. */
#include <stdint.h>

/* Outside iDriveDeck's IPC range 42860-42879 (its tests reserve the whole range). */
enum { TAXI_ACTIVE_PORT = 42890,          /* one TaxiMeter worker at a time */
       TAXI_DRIVE_PORT = 42891,           /* worker -> plugin samples (v1.3 used 42867) */
       TAXI_STALE_MS = 3000,              /* no good sample for 3 s: speed lost */
       TAXI_POLL_MS = 1000,
       TAXI_RPM_POLL_MS = 5000,           /* v1.8.1: the engine speed is asked this often (it was every second) ... */
       TAXI_SPEED_JUMP_KMH = 20 };        /* ... and at once when the speed moves this much between two samples */
enum taxi_link_status { TAXI_LINK_OK = 0, TAXI_LINK_BUSY = 1,    /* another app held the diagnostic link */
                        TAXI_LINK_DOWN = 2,                      /* no gateway / tunnel, or no reply */
                        TAXI_LINK_REFUSED = 3 };                 /* the DME answered without a speed */

enum taxi_transport { TAXI_VIA_NONE = 0, TAXI_VIA_HSFZ = 1, TAXI_VIA_MOST = 2 };

struct taxi_frame {
    uint64_t sampled_ms;
    int32_t kph;          /* -1 when status is not OK */
    int32_t status;       /* taxi_link_status */
    int32_t mode;         /* taxi_drive_mode (taxi_meter.h), TAXI_MODE_UNKNOWN until the signal is wired */
    int32_t transport;    /* taxi_transport: which path answered */
    int32_t rpm;          /* v1.5: engine speed (OBD 01 0C), -1 when unknown; v1.8.1: up to 5 s old */
    int32_t probe_pct;    /* v1.6.2: MOST watch state 101-104; -1 when not watching */
    int32_t cf0;          /* v1.7.0: MOST 05.00 fkt CF0 first byte once set (drive mode), -1 unknown */
    int32_t gear;         /* v1.7.0: MOST 05.00 fkt 228 (P 03, R 02, N 01, D 05, 00 none), -1 unknown */
    int32_t program;      /* v1.7.0: MOST C0.05 fkt D09 first byte (D 00, S 01, M 02), -1 unknown */
    int32_t reserved;     /* keeps the size a multiple of 8 on every compiler (48 bytes) */
};

#endif
