/* Read-only watch of vehicle signals the iDrive itself receives over MOST (taxi meter v1.6.2).
 *
 * IDEmu's map of the NBT EVO HMI (idemu/data/hmi_most_map.json) shows the driving mode and the gear arriving as
 * MOST properties: FBlock Vehicle 05.00 - 0x228 GearBox (P/R/N/D), 0x22C CReverseGear, 0xCC2 CGearIndicator,
 * 0xCEC CFESDriveDynamics, 0xCED CFESInterior, 0xCEE CFESDriveStrategy, 0xCEF CFESDisplay,
 * 0xCF0 CFESVehicleDynamicSwitchHMI; FBlock CANDevicesHybrid C0.05 - 0xD09 CGearboxProgramDisplay.
 * The meaning of their bytes is not known yet: the watcher asks each one with OpType Get (0x1, read-only) and
 * logs the raw Status / Error bytes whenever they change, so a drive with the mode and gear changed in a known
 * order shows which bytes carry what. One DSI client per process: each FBlock is watched by its own process. */
#ifndef MOST_WATCH_H
#define MOST_WATCH_H

#include <signal.h>
#include <stddef.h>
#include <stdint.h>

#define MOST_WATCH_MAX_FKT 16
#define MOST_WATCH_BYTES   32

enum most_watch_state {
    MW_CONNECTING = 1,   /* waiting for the DSI server / the target */
    MW_UP_SILENT = 2,    /* target up, nothing answered yet */
    MW_UP_REPLIES = 3,   /* target up, at least one property answered */
    MW_NO_ACCESS = 4     /* no DSI library, no server, or the target was refused */
};

/* The change tracker (pure, tested on the host). */
struct mw_slot { uint16_t fkt; int seen; uint8_t op; size_t len; uint8_t data[MOST_WATCH_BYTES]; };
struct mw_table { uint8_t fblock, inst; int n; struct mw_slot slot[MOST_WATCH_MAX_FKT]; };

void mw_table_init(struct mw_table *t, uint8_t fblock, uint8_t inst, const uint16_t *fkts, int n);
/* 1 and a log line in out when (fkt, op, bytes) differs from the last one seen for that fkt; 0 otherwise
   (also for an fkt not in the table). Bytes past MOST_WATCH_BYTES are cut, the length stays. */
int mw_table_note(struct mw_table *t, uint16_t fkt, uint8_t op, const uint8_t *p, size_t n, char *out, size_t out_size);

/* Runs until *running reads 0 or the parent process changes: Get for every fkt each interval_ms. log() gets
   each change line and a few state lines; state() gets enum most_watch_state when it changes; value() (v1.7.0,
   may be 0) gets the bytes of each changed Status reply. */
void most_watch_run(uint8_t fblock, uint8_t inst, const uint16_t *fkts, int n, unsigned interval_ms,
                    void (*log)(const char *line), void (*state)(int st),
                    void (*value)(uint16_t fkt, const uint8_t *p, size_t n), const volatile sig_atomic_t *running);

#endif
