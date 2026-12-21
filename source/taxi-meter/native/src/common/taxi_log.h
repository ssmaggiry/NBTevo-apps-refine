#ifndef TAXI_LOG_H
#define TAXI_LOG_H

#define TAXI_USB_LOG_DIR "Taxi Meter Log"   /* v1.6.2: logs go into this folder at the top of the stick */
/* TaxiMeter settings and error log. Plain C99 + POSIX, no head-unit dependency, host-tested.
 *
 * Files live outside the plugin folder (an update replaces Plugins/TaxiMeter), next to the other apps' prefs:
 *   <dir>/sport_link        present = "스포츠할증 실차연동" checked
 *   <dir>/ride              v1.8.0: the last ride (fare, distance, times), restored at start (taxi_ride_parse)
 *   <dir>/logs/taxi.log     this start's log; taxi.log.1 .. taxi.log.4 the four starts before (5 kept in all)
 *   <dir>/logs/probe.log    the worker's driving-mode probe (read-only DID reads, while 실차연동 is checked); copied too
 * "로그를 USB에 복사" copies them to the top folder of every writable stick as
 *   taxi_<MMDD>_<HHMM>_now.log, taxi_<MMDD>_<HHMM>_prev1.log .. prev4.log
 * Sticks are found like iDriveDeck's USB updates do: /fs/usb<N> and /mnt/umass<N...>. */

#ifdef __cplusplus
extern "C" {
#endif

#define TAXI_DATA_DIR "/var/opt/hmi/data/ID5/TaxiMeter"
enum { TAXI_LOG_KEEP = 5, TAXI_LOG_MAX_BYTES = 65536 };

typedef struct {
    char dir[192];       /* settings folder */
    char log[224];       /* <dir>/logs/taxi.log */
    int ready;           /* the log folder exists and the log could be opened once */
    int full;            /* size cap reached: one note was written, later lines dropped */
} taxi_log;

/* Makes <dir>/logs, shifts taxi.log -> .1 -> ... -> .4 (the oldest is dropped) and starts a new taxi.log.
 * Call once per plugin start. Returns 1 when the log is writable. */
int taxi_log_open(taxi_log *l, const char *dir);
/* Appends "YYYY-MM-DD HH:MM:SS <level> <text>". level: "INFO" or "ERROR". Never fails loudly. */
void taxi_log_line(taxi_log *l, const char *level, const char *text);

/* The checkbox, stored as a flag file. */
int taxi_pref_get(const taxi_log *l, const char *name);
int taxi_pref_set(const taxi_log *l, const char *name, int on);   /* 1 on success */

/* v1.8.0: a small text file in the settings folder (the saved ride, <dir>/ride). Written to <name>.tmp, synced and
 * renamed over <name>, so a power cut leaves the old or the new file, never half of one. */
int taxi_data_write(const taxi_log *l, const char *name, const char *text);    /* 1 on success */
int taxi_data_read(const taxi_log *l, const char *name, char *buf, unsigned size);   /* bytes read; -1 none or too big */

/* Copy result. count: files copied to the first writable stick. */
typedef enum { TAXI_USB_OK = 0, TAXI_USB_NO_STICK = 1, TAXI_USB_READ_ONLY = 2, TAXI_USB_NO_LOGS = 3 } taxi_usb_result;
/* roots: NULL-terminated list of "dir:prefix" pairs, e.g. {"/fs:usb", "/mnt:umass", 0}; NULL = those two.
 * stamp: "MMDD_HHMM" (NULL = now). */
taxi_usb_result taxi_log_copy_usb(const taxi_log *l, const char *const *roots, const char *stamp, int *count,
                                  char *where, unsigned where_size);

/* The mounted sticks ("<root>/<prefix><digit><alnum...>" folders), sorted; roots as above. Returns how many. */
int taxi_usb_mounts(const char *const *roots, char mounts[][128], int max);
int taxi_usb_writable(const char *mount);

#ifdef __cplusplus
}
#endif
#endif
