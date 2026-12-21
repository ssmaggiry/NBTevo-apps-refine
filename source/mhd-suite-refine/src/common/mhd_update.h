#ifndef MHD_UPDATE_H
#define MHD_UPDATE_H
/* MHD+ Suite Refine (MhdMaps) update from a USB stick, run by the plugin (no SSH, no root). Adapted from
 * TaxiMeter's taxi_update (same author). Plain C99 + POSIX, host-tested.
 *
 * The stick holds a folder (any name, at its top or up to two levels down; the highest VERSION wins) with:
 *   SHA256SUMS     "<sha256>  MhdMaps/<file>" for every file below
 *   MhdMaps/       libMhdMaps.so MhdMaps.xml MhdMaps.manifest MhdMaps_ALL_Images.zip VERSION,
 *                  mhd-maps-qnx and exhaust-flap-worker-qnx (always from v1.5.4; optional for older packages)
 * Nothing on the head unit changes unless every check passes: every required file listed and present, no other
 * names, every SHA-256 equal, the binaries 32-bit ARM ELF, the manifest names MhdMaps with connector 103.
 * Then: copy to <data>/stage, hash again, carry over the installed workers and gateway-ip.txt when the package has
 * none, move the live folder to PluginBackups/MhdMaps-<time>, move the stage into Plugins. If the last move fails the
 * backup goes back. v1.5.4: after a good install only that newest MhdMaps-<time> backup is kept. */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    MHD_UPD_OK = 0,
    MHD_UPD_NO_STICK, MHD_UPD_NOT_FOUND, MHD_UPD_BAD_LIST, MHD_UPD_MISSING, MHD_UPD_CHECKSUM,
    MHD_UPD_NOT_ARM, MHD_UPD_WRONG_APP, MHD_UPD_COPY, MHD_UPD_SWAP, MHD_UPD_SWAP_RESTORED
} mhd_update_result;

typedef struct {
    const char *const *roots;   /* stick roots as for mhd_log_copy_usb (NULL = /fs:usb, /mnt:umass) */
    const char *plugins;        /* e.g. /var/opt/hmi/data/ID5/Plugins */
    const char *backups;        /* e.g. /var/opt/hmi/data/ID5/PluginBackups */
    const char *data;           /* settings folder, holds stage/ (e.g. MHD_DATA_DIR) */
    const char *stamp;          /* backup name suffix, NULL = now (YYYYMMDD-HHMMSS) */
} mhd_update_paths;

/* version: the installed version afterwards ("?" if the package has none). detail: what failed, for the log. */
mhd_update_result mhd_update_from_usb(const mhd_update_paths *p, char *version, unsigned version_size,
                                        char *detail, unsigned detail_size);

/* Reads <dir>/VERSION's first line into out ("?" when missing). */
void mhd_read_version(const char *dir, char *out, unsigned size);

/* SHA-256 of a file as 64 lowercase hex characters; 0 if it cannot be read. */
int mhd_sha256_file(const char *path, char hex[65]);

#ifdef __cplusplus
}
#endif
#endif
