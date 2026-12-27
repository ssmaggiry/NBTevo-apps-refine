/* Engine fault codes (v1.6.0): turns the text the worker prints (mhd-maps-qnx --codes / --clear) into screen rows.
 * First line: the result. Then one "XXXXXX  status XX" line per code, and sometimes a closing remark. */
#ifndef MHD_CODES_H
#define MHD_CODES_H

#include "mhd_log.h"
#include <time.h>

#ifdef __cplusplus
extern "C" {
#endif

enum { MHD_CODES_ROWS = 4, MHD_CODES_MAX = 128, MHD_CODES_TEXT = 4608 };

typedef struct { unsigned code, status; } mhd_code;
typedef struct {
    char head[96];                 /* the worker's first line */
    mhd_code item[MHD_CODES_MAX];
    unsigned count;
} mhd_codes;

void mhd_codes_parse(const char *text, mhd_codes *out);
unsigned mhd_codes_pages(const mhd_codes *c);                      /* at least 1 */
/* "Engine: 6 codes  (1/2)"; the page is left out when there is only one */
void mhd_codes_head(const mhd_codes *c, unsigned page, char *out, unsigned size);
/* Row 0..3 of a page: "100213   Active" and its description. Both empty past the last code. */
void mhd_codes_row(const mhd_codes *c, unsigned page, unsigned row, char *code, unsigned code_size,
                   const char **description);

/* [코드 지우기] (v1.6.3): the first press only asks, a second one within five seconds clears. now_ms: any steady clock. */
enum { MHD_CONFIRM_MS = 5000 };
typedef struct { int armed; unsigned at; } mhd_confirm;
int mhd_confirm_press(mhd_confirm *c, unsigned now_ms);     /* 1: confirmed */
int mhd_confirm_expired(mhd_confirm *c, unsigned now_ms);   /* 1: the time ran out just now, take the question away */

/* 1 when c is a code list the DME gave (also an empty one), 0 for an error or a progress line */
int mhd_codes_valid(const mhd_codes *c);
/* [USB에 저장]: writes every code (number, status, description) and the time of the reading to the first writable stick as
 * "logs/MHD Suite Refine Log/DME_Fault_Code_<YYYYMMDD>_<HHMMSS>.txt" (Korean time of the reading, so saving one reading twice
 * makes one file). roots: as for mhd_usb_mounts. where: the file's path. */
mhd_usb_result mhd_codes_save_usb(const mhd_codes *c, time_t read_at, const char *version, const char *const *roots,
                                  char *where, unsigned where_size);

#ifdef __cplusplus
}
#endif
#endif
