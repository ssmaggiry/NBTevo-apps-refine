/* MHD Map Logging Mode: while this file exists no app of the owner's asks the car anything, so that an MHD adapter on the OBD
 * port can log a map undisturbed. The file is the whole agreement with HUD Advanced and DDU, which only look whether it is
 * there: its content means nothing, and it lies outside the plugin folders, so restarts and updates keep it. */
#ifndef MHD_LOGGING_H
#define MHD_LOGGING_H
#include <errno.h>
#include <fcntl.h>
#include <unistd.h>

#ifndef MHD_LOGGING_FILE
#define MHD_LOGGING_FILE "/var/opt/hmi/data/ID5/mhd_logging_mode"
#endif

static inline int mhd_logging_on(const char *path) { return access(path, F_OK) == 0; }

/* 0 when the file is as asked, -1 when it could not be made or removed. */
static inline int mhd_logging_set(const char *path, int on) {
    int fd;
    if (!on) return unlink(path) == 0 || errno == ENOENT ? 0 : -1;
    fd = open(path, O_WRONLY | O_CREAT, 0644);
    if (fd < 0) return -1;
    (void)fsync(fd);    /* the car may be switched off soon after */
    return close(fd);
}

#endif
