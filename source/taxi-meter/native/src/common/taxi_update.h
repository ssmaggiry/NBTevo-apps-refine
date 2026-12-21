#ifndef TAXI_UPDATE_H
#define TAXI_UPDATE_H
/* TaxiMeter update from a USB stick, run by the plugin (no SSH, no root: the HMI's own rights, as iDriveDeck's
 * "ID6 App Updates" replaces Plugins folders). Plain C99 + POSIX, host-tested.
 *
 * The stick holds a package folder (v1.7.2: any name, at the stick's top or up to two folders down, so the folder
 * unpacked from the release zip goes onto the stick as it is; with several, the highest VERSION is installed):
 *   <folder>/SHA256SUMS       "<sha256>  TaxiMeter/<file>" for every file below
 *   <folder>/TaxiMeter/       libTaxiMeter.so shift-deck-qnx TaxiMeter.xml TaxiMeter.manifest
 *                             TaxiMeter_ALL_Images.zip, and VERSION
 * Nothing on the head unit changes unless every check passes:
 *   every required file listed and present, no other names, every SHA-256 equal, both binaries 32-bit ARM ELF,
 *   the manifest names the TaxiMeter plugin with connector 150.
 * Then: copy to <data>/stage (same partition as Plugins), hash again, move the live folder to
 * PluginBackups/TaxiMeter-<time>, move the stage into Plugins. If the last move fails the backup goes back.
 * v1.7.3: after a good install the older TaxiMeter-<time> backups are removed (only the newest, the version replaced, stays). */

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    TAXI_UPD_OK = 0,
    TAXI_UPD_NO_STICK, TAXI_UPD_NOT_FOUND, TAXI_UPD_BAD_LIST, TAXI_UPD_MISSING, TAXI_UPD_CHECKSUM,
    TAXI_UPD_NOT_ARM, TAXI_UPD_WRONG_APP, TAXI_UPD_COPY, TAXI_UPD_SWAP, TAXI_UPD_SWAP_RESTORED
    /* v1.7.2: mode.txt (TAXI_UPD_MODE_OK, TAXI_UPD_BAD_MODE) is no longer read */
} taxi_update_result;

typedef struct {
    const char *const *roots;   /* stick roots as for taxi_log_copy_usb (NULL = /fs:usb, /mnt:umass) */
    const char *plugins;        /* e.g. /var/opt/hmi/data/ID5/Plugins */
    const char *backups;        /* e.g. /var/opt/hmi/data/ID5/PluginBackups */
    const char *data;           /* settings folder, holds stage/ (e.g. TAXI_DATA_DIR) */
    const char *stamp;          /* backup name suffix, NULL = now (YYYYMMDD-HHMMSS) */
} taxi_update_paths;

/* version: the installed version afterwards ("?" if the package has none). detail: what failed, for the log. */
taxi_update_result taxi_update_from_usb(const taxi_update_paths *p, char *version, unsigned version_size,
                                        char *detail, unsigned detail_size);

/* Reads <dir>/VERSION's first line into out ("?" when missing). */
void taxi_read_version(const char *dir, char *out, unsigned size);

/* SHA-256 of a file as 64 lowercase hex characters; 0 if it cannot be read. */
int taxi_sha256_file(const char *path, char hex[65]);

#ifdef __cplusplus
}
#endif
#endif
