#ifndef __QNX__
#define _POSIX_C_SOURCE 200809L   /* host builds; QNX headers expose these by default */
#endif
#include "mhd_codes.h"
#include "dme_descriptions.h"
#include "mhd_time.h"

#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

/* ISO 14229 status bits: 0x01 failing now, 0x08 confirmed (stored), 0x04 pending */
static const char *state_name(unsigned status) {
    if (status & 0x01u) return "Active";
    if (status & 0x08u) return "Stored";
    if (status & 0x04u) return "Pending";
    return "";
}

void mhd_codes_parse(const char *text, mhd_codes *out) {
    const char *p = text ? text : "";
    size_t n = strcspn(p, "\r\n");
    memset(out, 0, sizeof *out);
    snprintf(out->head, sizeof out->head, "%.*s", (int)(n < sizeof out->head ? n : sizeof out->head - 1), p);
    if (!out->head[0]) snprintf(out->head, sizeof out->head, "No diagnostic result returned");
    for (p += n; *p && out->count < MHD_CODES_MAX; p += strcspn(p, "\r\n")) {
        unsigned code, status;
        int used = 0;
        p += strspn(p, "\r\n");
        if (sscanf(p, "%6x  status %2x%n", &code, &status, &used) == 2 && used == 17) {
            out->item[out->count].code = code;
            out->item[out->count].status = status;
            ++out->count;
        }
    }
}

unsigned mhd_codes_pages(const mhd_codes *c) {
    return c->count ? (c->count + MHD_CODES_ROWS - 1) / MHD_CODES_ROWS : 1u;
}

void mhd_codes_head(const mhd_codes *c, unsigned page, char *out, unsigned size) {
    const unsigned pages = mhd_codes_pages(c);
    if (pages > 1) snprintf(out, size, "%s  (%u/%u)", c->head, page % pages + 1, pages);
    else snprintf(out, size, "%s", c->head);
}

void mhd_codes_row(const mhd_codes *c, unsigned page, unsigned row, char *code, unsigned code_size,
                   const char **description) {
    const unsigned i = page % mhd_codes_pages(c) * MHD_CODES_ROWS + row;
    if (row >= MHD_CODES_ROWS || i >= c->count) {
        snprintf(code, code_size, "%s", "");
        *description = "";
        return;
    }
    snprintf(code, code_size, "%06X   %s", c->item[i].code, state_name(c->item[i].status));
    *description = dme_code_description(c->item[i].code);
}

int mhd_confirm_press(mhd_confirm *c, unsigned now_ms) {
    if (c->armed && now_ms - c->at < 300u) return 0;      /* one press that arrives twice */
    if (c->armed && now_ms - c->at <= MHD_CONFIRM_MS) { c->armed = 0; return 1; }
    c->armed = 1;
    c->at = now_ms;
    return 0;
}

int mhd_confirm_expired(mhd_confirm *c, unsigned now_ms) {
    if (!c->armed || now_ms - c->at + 50u < MHD_CONFIRM_MS) return 0;      /* a timer may come a little early */
    c->armed = 0;
    return 1;
}

int mhd_codes_valid(const mhd_codes *c) {
    return !strncmp(c->head, "Engine: ", 8) || strstr(c->head, " remain") != 0;
}

static int write_codes(const char *path, const mhd_codes *c, const char *when, const char *version) {
    unsigned i;
    int ok, fd;
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    fprintf(f, "DME Fault Code\r\nRead: %s (KST)\r\nMHD+ Suite Refine v%s\r\n\r\n%s\r\n", when, version, c->head);
    for (i = 0; i < c->count; ++i)
        fprintf(f, "%06X  %-7s  (status %02X)  %s\r\n", c->item[i].code, state_name(c->item[i].status),
                c->item[i].status, dme_code_description(c->item[i].code));
    ok = fflush(f) == 0 && !ferror(f);
    fd = fileno(f);
    if (fd >= 0) fsync(fd);              /* the stick may be pulled right after */
    if (fclose(f) != 0) ok = 0;
    if (!ok) unlink(path);
    return ok;
}

mhd_usb_result mhd_codes_save_usb(const mhd_codes *c, time_t read_at, const char *version, const char *const *roots,
                                  char *where, unsigned where_size) {
    char mounts[8][128], folder[200], stamp[32] = "00000000_000000", when[32] = "?";
    struct tm t;
    int n, m;
    if (where_size) where[0] = 0;
    n = mhd_usb_mounts(roots, mounts, 8);
    if (n == 0) return MHD_USB_NO_STICK;
    if (mhd_kst(read_at, &t)) {
        strftime(stamp, sizeof stamp, "%Y%m%d_%H%M%S", &t);
        strftime(when, sizeof when, "%Y-%m-%d %H:%M:%S", &t);
    }
    for (m = 0; m < n; ++m) {
        if (!mhd_usb_writable(mounts[m])) continue;
        if (!mhd_usb_log_folder(mounts[m], folder, sizeof folder)) continue;
        snprintf(where, where_size, "%s/DME_Fault_Code_%s.txt", folder, stamp);
        if (write_codes(where, c, when, version)) return MHD_USB_OK;
    }
    return MHD_USB_READ_ONLY;
}
