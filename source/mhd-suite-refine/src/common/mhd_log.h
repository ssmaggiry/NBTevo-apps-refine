#ifndef MHD_LOG_H
#define MHD_LOG_H
/* MHD+ Suite Refine log. Plain C99 + POSIX, no head-unit dependency, host-tested.
 *
 * Adapted from TaxiMeter's taxi_log (same author). Files live outside the plugin folder (an update replaces
 * Plugins/MhdMaps):
 *   <dir>/last-map.txt      the last map the DME accepted (written by the plugin)
 *   <dir>/logs/mhd.log      this start's log; mhd.log.1 .. mhd.log.4 the four starts before (5 kept in all)
 * "로그를 USB에 복사" copies them to the top folder of every writable stick as
 *   mhd_<MMDD>_<HHMM>_now.log, mhd_<MMDD>_<HHMM>_prev1.log .. prev4.log
 * Sticks are found like iDriveDeck's USB updates do: /fs/usb<N> and /mnt/umass<N...>. */

#ifdef __cplusplus
extern "C" {
#endif

/* Folder made at the top of the stick for the copied logs (v1.5.1). */
#define MHD_USB_LOG_FOLDER "MHD Suite Refine Log"
#define MHD_DATA_DIR "/var/opt/hmi/data/ID5/MhdMapsData"
enum { MHD_LOG_KEEP = 5, MHD_LOG_MAX_BYTES = 65536 };

typedef struct {
    char dir[192];       /* settings folder */
    char log[224];       /* <dir>/logs/mhd.log */
    int ready;           /* the log folder exists and the log could be opened once */
    int full;            /* size cap reached: one note was written, later lines dropped */
} mhd_log;

/* Makes <dir>/logs, shifts mhd.log -> .1 -> ... -> .4 (the oldest is dropped) and starts a new mhd.log.
 * Call once per plugin start. Returns 1 when the log is writable. */
int mhd_log_open(mhd_log *l, const char *dir);
/* Appends "YYYY-MM-DD HH:MM:SS <level> <text>". level: "INFO" or "ERROR". Never fails loudly. */
void mhd_log_line(mhd_log *l, const char *level, const char *text);

/* The checkbox, stored as a flag file. */
int mhd_pref_get(const mhd_log *l, const char *name);
int mhd_pref_set(const mhd_log *l, const char *name, int on);   /* 1 on success */

/* Copy result. count: files copied to the first writable stick. */
typedef enum { MHD_USB_OK = 0, MHD_USB_NO_STICK = 1, MHD_USB_READ_ONLY = 2, MHD_USB_NO_LOGS = 3 } mhd_usb_result;
/* roots: NULL-terminated list of "dir:prefix" pairs, e.g. {"/fs:usb", "/mnt:umass", 0}; NULL = those two.
 * stamp: "MMDD_HHMM" (NULL = now). */
mhd_usb_result mhd_log_copy_usb(const mhd_log *l, const char *const *roots, const char *stamp, int *count,
                                  char *where, unsigned where_size);

/* The mounted sticks ("<root>/<prefix><digit><alnum...>" folders), sorted; roots as above. Returns how many. */
int mhd_usb_mounts(const char *const *roots, char mounts[][128], int max);
int mhd_usb_writable(const char *mount);

#ifdef __cplusplus
}
#endif
#endif
