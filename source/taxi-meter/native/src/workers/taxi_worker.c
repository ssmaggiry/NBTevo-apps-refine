/* TaxiMeter speed worker (installed as shift-deck-qnx, the name v1.3's USB update expects).
 *
 * Same diagnostic path as iDriveDeck's LaunchDeck / ShiftDeck worker (diag_link.c: the head unit's MOST tunnel to
 * the DME, or HSFZ to the gateway, sharing the loopback lease with the other decks), but a taxi meter needs little:
 *   - OBD PID 0x0D once a second (--interval), then the lease is given back at once, so other apps get the link;
 *   - v1.8.1: OBD PID 0x0C (engine speed) every 5 s, and at once when the speed looks odd (rpm_due);
 *   - every second a taxi_frame with the speed and why it is missing (busy / no link / refused);
 *   - --most-watch (v1.6.2): what the iDrive itself receives over MOST (drive mode, gear), read-only, changes
 *     logged to <log-dir>/probe.log. v1.7.0: the drive mode (CF0), gear (228) and gear program (D09) also go to
 *     the plugin in every taxi_frame; the DME probe (0x22 over D000-DFFF, no answer on the car) and mode.txt are
 *     gone. --probe, --probe-file and --mode-file are still accepted and ignored (older plugins pass them).
 *   - --link-file (v1.8.2): the path that last gave a speed ("most" / "hsfz"). "most" there: MOST is tried first, instead
 *     of after five failed gateway connects (9-10 s without a speed on the car, 2026-12-23);
 *   - one worker only: a second one exits before it logs or touches the link.
 *
 *   shift-deck-qnx --host <IPv4|auto> --udp-port 42891 [--port 6801] [--interval 1000] [--transport auto|hsfz|most]
 *                  [--most-watch] [--log-dir DIR] [--link-file FILE] [--cycles N]
 */
#define _POSIX_C_SOURCE 200809L
#include "gauge_core.h"
#include "diagnostic_lease.h"
#include "gauge_coexistence.h"
#include "diag_link.h"
#include "drive_frame.h"
#include "taxi_frame.h"
#include "taxi_meter.h"
#include "taxi_time.h"
#include "most/most_watch.h"
#include <fcntl.h>
#include <sys/wait.h>
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static unsigned number(const char *s, unsigned lo, unsigned hi) {
    char *end; unsigned long n = strtoul(s, &end, 10);
    if (!*s || *end || n < lo || n > hi) { fprintf(stderr, "Invalid number: %s\n", s); exit(2); }
    return (unsigned)n;
}


/* ---------- signal log (probe.log) ---------- */
enum { PROBE_LOG_MAX = 512 * 1024 };
static char probe_log[256];

static void probe_write(const char *text) {
    struct stat st;
    FILE *f;
    char stamp[32], old[272];
    time_t now = time(0);
    struct tm tmv;
    if (!probe_log[0]) return;
    if (stat(probe_log, &st) == 0 && st.st_size > PROBE_LOG_MAX) {
        snprintf(old, sizeof old, "%s.1", probe_log);
        rename(probe_log, old);
    }
    f = fopen(probe_log, "a");
    if (!f) return;
    if (taxi_kst(now, &tmv)) strftime(stamp, sizeof stamp, "%m-%d %H:%M:%S", &tmv);
    else snprintf(stamp, sizeof stamp, "?");
    fprintf(f, "%s %s\n", stamp, text);
    fclose(f);
}

/* ------------------------------------------------------------------ v1.6.2: MOST signal watch (read-only) */
/* What the iDrive receives over MOST (IDEmu's HMI map): driving mode and gear. One process per FBlock, each with
 * its own DSI client; they report their state through a pipe and log changes into probe.log. */
static const uint16_t watch_vehicle[] = {0x228, 0x22C, 0xCC2, 0xCEC, 0xCED, 0xCEE, 0xCEF, 0xCF0};
static const uint16_t watch_hybrid[] = {0xD09};
/* Pipe from a watcher process: one byte 1..4 (enum most_watch_state), or a value message: WATCH_MSG_* and its
 * bytes. Each message is one write() (atomic on a pipe), read back a byte at a time. */
enum { WATCH_MSG_CF0 = 0xF0, WATCH_MSG_GEAR = 0xF1, WATCH_MSG_PROGRAM = 0xF2 };
static struct { pid_t pid; int fd, state; unsigned char msg[3]; int have, need; } watchers[2] = {{-1, -1, 0, {0}, 0, 0}, {-1, -1, 0, {0}, 0, 0}};
static int watch_pipe = -1;
static int watch_cf0 = -1, watch_gear = -1, watch_program = -1;   /* last values (parent side) */
static void watch_state(int st) { unsigned char b = (unsigned char)st; if (write(watch_pipe, &b, 1) != 1) {} }
static void watch_value(uint16_t fkt, const uint8_t *p, size_t n) {
    unsigned char m[3];
    size_t len = 0;
    if (fkt == 0xCF0 && n >= 2) { m[0] = WATCH_MSG_CF0; m[1] = p[0]; m[2] = p[1]; len = 3; }
    else if (fkt == 0x228 && n >= 1) { m[0] = WATCH_MSG_GEAR; m[1] = p[0]; len = 2; }
    else if (fkt == 0xD09 && n >= 1) { m[0] = WATCH_MSG_PROGRAM; m[1] = p[0]; len = 2; }
    if (len && write(watch_pipe, m, len) != (ssize_t)len) {}
}
static void watch_take(int w, unsigned char b) {
    if (!watchers[w].need) {
        if (b == WATCH_MSG_CF0) { watchers[w].need = 3; watchers[w].have = 0; }
        else if (b == WATCH_MSG_GEAR || b == WATCH_MSG_PROGRAM) { watchers[w].need = 2; watchers[w].have = 0; }
        else { watchers[w].state = b; return; }
    }
    watchers[w].msg[watchers[w].have++] = b;
    if (watchers[w].have < watchers[w].need) return;
    watchers[w].need = 0;
    if (watchers[w].msg[0] == WATCH_MSG_CF0) {
        if (watchers[w].msg[2] == 0x00) watch_cf0 = watchers[w].msg[1];   /* 01 while changing: keep the last set mode */
    } else if (watchers[w].msg[0] == WATCH_MSG_GEAR) watch_gear = watchers[w].msg[1];
    else watch_program = watchers[w].msg[1];
}

static void watch_start(int keep_out) {
    int w;
    for (w = 0; w < 2; ++w) {
        int fd[2];
        pid_t pid;
        if (pipe(fd) != 0) continue;
        pid = fork();
        if (pid == 0) {
            close(fd[0]);
            close(keep_out);                                     /* the single-instance port stays the parent's */
            watch_pipe = fd[1];
            diag_link_signals();
            if (w == 0) most_watch_run(0x05, 0x00, watch_vehicle, 8, 1000, probe_write, watch_state, watch_value, &diag_running);
            else most_watch_run(0xC0, 0x05, watch_hybrid, 1, 1000, probe_write, watch_state, watch_value, &diag_running);
            _exit(0);
        }
        close(fd[1]);
        if (pid < 0) { close(fd[0]); continue; }
        fcntl(fd[0], F_SETFL, fcntl(fd[0], F_GETFL) | O_NONBLOCK);
        watchers[w].pid = pid;
        watchers[w].fd = fd[0];
        watchers[w].state = MW_CONNECTING;
    }
}

/* 101 connecting, 102 up but silent, 103 replies arriving, 104 no access (frame.probe_pct); -1 when not watching. */
static int watch_report(void) {
    int w, best = 0, any = 0, none = 1;
    for (w = 0; w < 2; ++w) {
        unsigned char b;
        if (watchers[w].fd < 0) continue;
        any = 1;
        while (read(watchers[w].fd, &b, 1) == 1) watch_take(w, b);
        if (watchers[w].state == MW_UP_REPLIES) best = 3;
        else if (watchers[w].state == MW_UP_SILENT && best < 2) best = 2;
        else if (watchers[w].state == MW_CONNECTING && best < 1) best = 1;
        if (watchers[w].state != MW_NO_ACCESS) none = 0;
    }
    if (!any) return -1;
    return 100 + (best ? best : none ? 4 : 1);
}

static void watch_stop(void) {
    int w;
    for (w = 0; w < 2; ++w)
        if (watchers[w].pid > 0) kill(watchers[w].pid, SIGTERM);
    for (w = 0; w < 2; ++w) {
        int i;
        if (watchers[w].pid <= 0) continue;
        for (i = 0; i < 30 && waitpid(watchers[w].pid, 0, WNOHANG) == 0; ++i) poll(0, 0, 100);
        if (i == 30) { kill(watchers[w].pid, SIGKILL); waitpid(watchers[w].pid, 0, 0); }
        close(watchers[w].fd);
    }
}

/* Progress kept between runs: a checksum of the candidate list, where the pass stands, one state byte each. */
/* ---------- link ---------- */
enum { LEASE_WAIT_MS = 600, LEASE_POLL_MS = 20 };

/* diag_link_up, but when another app holds the lease (HSFZ) keep asking for up to LEASE_WAIT_MS: each try tells
 * the holder someone waits, and a loop worker steps aside within its lease (<= 500 ms). Sets *busy when it never
 * came free. */
static int link_up_wait(struct diag_link *l, int *busy) {
    const uint64_t until = bd_mono_ms() + LEASE_WAIT_MS;
    *busy = 0;
    for (;;) {
        int up;
        errno = 0;
        up = diag_link_up(l);
        if (up) return 1;
        if (diag_link_on_most(l) || !l->cfg.host || errno != EADDRINUSE) return 0;
        if (bd_mono_ms() >= until || !diag_running) { *busy = 1; return 0; }
        poll(0, 0, LEASE_POLL_MS);
    }
}

/* ---------- the path that worked last (v1.8.2) ---------- */
enum { LINK_FORGET_CYCLES = 15 };         /* remembered MOST, but no speed at all for this many cycles: forget it */

static int link_was_most(const char *path) {
    char word[8] = "";
    FILE *f = path ? fopen(path, "r") : 0;
    if (!f) return 0;
    if (fscanf(f, "%7s", word) != 1) word[0] = 0;
    fclose(f);
    return !strcmp(word, "most");
}

static void link_remember(const char *path, int most) {
    char tmp[272];
    FILE *f;
    int ok;
    if (!path || snprintf(tmp, sizeof tmp, "%s.new", path) >= (int)sizeof tmp) return;
    f = fopen(tmp, "w");
    if (!f) return;
    ok = fputs(most ? "most\n" : "hsfz\n", f) >= 0;
    if (fclose(f) != 0) ok = 0;
    if (!ok || rename(tmp, path) != 0) remove(tmp);
}

/* ---------- speed ---------- */
/* status: 0 ok (kph set), else taxi_link_status. -1 when the link was lost. */
static int read_speed(struct diag_link *link, int *kph, int *status) {
    const unsigned char req[] = {0x01, 0x0d}, prefix[] = {0x41, 0x0d};
    unsigned char reply[4];
    unsigned negative;
    int n = diag_link_request(link, 0x12, req, sizeof req, prefix, sizeof prefix, reply, sizeof reply, 400, &negative);
    *kph = -1;
    if (n == -1) { *status = TAXI_LINK_DOWN; return -1; }
    if (n == -3) { *status = TAXI_LINK_BUSY; return 0; }
    if (n == 3) { *kph = reply[2]; *status = TAXI_LINK_OK; return 0; }
    *status = TAXI_LINK_REFUSED;
    return 0;
}

/* Engine speed, OBD 01 0C: (A*256+B)/4 rpm. -1 when the DME does not give it. */
static int read_rpm(struct diag_link *link) {
    const unsigned char req[] = {0x01, 0x0c}, prefix[] = {0x41, 0x0c};
    unsigned char reply[4];
    unsigned negative;
    int n = diag_link_request(link, 0x12, req, sizeof req, prefix, sizeof prefix, reply, sizeof reply, 400, &negative);
    return n == 4 ? (reply[2] << 8 | reply[3]) / 4 : -1;
}

/* v1.8.1 (the owner, 2026-12-21): the engine speed only tells a stopped engine (the DME then reports a made-up speed), so
 * it is asked every TAXI_RPM_POLL_MS instead of every second. Asked at once when it is unknown, when the speed is not a
 * real one (over TAXI_SPEED_MAX_KMH: 255 with the engine off), when it jumps, and when the car moves while the engine was
 * last seen off. In between the last value goes out. */
static int rpm_due(uint64_t now, uint64_t asked, int rpm, int kph, int last_kph) {
    const int jump = kph > last_kph ? kph - last_kph : last_kph - kph;
    if (rpm < 0 || last_kph < 0) return 1;
    if (kph > TAXI_SPEED_MAX_KMH || jump >= TAXI_SPEED_JUMP_KMH) return 1;
    if (rpm == 0 && kph > 0) return 1;
    return now - asked + 100 >= TAXI_RPM_POLL_MS;   /* 100 ms: the cycles are not exact */
}

int main(int argc, char **argv) {
    struct diag_link_cfg cfg = {0, 6801, DIAG_AUTO, DIAG_LOOP, "taxideck", 1};
    struct diag_link link;
    struct sockaddr_in dest;
    const char *log_dir = "/var/opt/hmi/data/ID5/TaxiMeter/logs";
    unsigned udp_port = TAXI_DRIVE_PORT, interval = TAXI_POLL_MS, cycles = 0, count = 0;
    int sock, active, i, watch = 0, lost;
    int last_rpm = -1, last_kph = -1;                                    /* the last good samples; -1 after a lost one */
    uint64_t rpm_asked = 0;
    const char *link_file = 0;
    int remembered, noted = 0;                                           /* noted: this run's path is in the file */
    const pid_t parent = getppid();
    for (i = 1; i < argc; ++i) {
        if (!strcmp(argv[i], "--host") && i + 1 < argc && !cfg.host) cfg.host = argv[++i];
        else if (!strcmp(argv[i], "--port") && i + 1 < argc) cfg.port = number(argv[++i], 1, 65535);
        else if (!strcmp(argv[i], "--udp-port") && i + 1 < argc) udp_port = number(argv[++i], 1, 65535);
        else if (!strcmp(argv[i], "--interval") && i + 1 < argc) interval = number(argv[++i], 250, 10000);
        else if (!strcmp(argv[i], "--cycles") && i + 1 < argc) cycles = number(argv[++i], 1, 100000);
        else if (!strcmp(argv[i], "--probe")) {}                           /* v1.7.0: gone, ignored */
        else if (!strcmp(argv[i], "--most-watch")) watch = 1;
        else if (!strcmp(argv[i], "--probe-file") && i + 1 < argc) ++i;
        else if (!strcmp(argv[i], "--log-dir") && i + 1 < argc) log_dir = argv[++i];
        else if (!strcmp(argv[i], "--link-file") && i + 1 < argc) link_file = argv[++i];
        else if (!strcmp(argv[i], "--mode-file") && i + 1 < argc) ++i;
        else if (!strcmp(argv[i], "--speed-only")) {}                      /* v1.3 plugin argument */
        else if (!strcmp(argv[i], "--transport") && i + 1 < argc && !strcmp(argv[i + 1], "auto")) ++i;
        else if (!strcmp(argv[i], "--transport") && i + 1 < argc && !strcmp(argv[i + 1], "hsfz")) { cfg.transport = DIAG_HSFZ; ++i; }
        else if (!strcmp(argv[i], "--transport") && i + 1 < argc && !strcmp(argv[i + 1], "most")) { cfg.transport = DIAG_MOST; ++i; }
        else return 2;
    }
    if ((!cfg.host && cfg.transport == DIAG_HSFZ) || parent <= 1) return 2;
    /* One worker only, checked before anything else: a second one leaves no log line and never touches the link
     * (v1.4 on the car started one every second and each wrote "probe start"). */
    active = gauge_bind(TAXI_ACTIVE_PORT);
    if (active < 0) return 3;                                              /* another TaxiMeter worker runs */
    if (native_android_auto_installed()) cfg.transport = DIAG_HSFZ;
    if (watch) {
        snprintf(probe_log, sizeof probe_log, "%s/probe.log", log_dir);
        probe_write("most watch start: driving mode and gear as the iDrive receives them (MOST Get, read-only)");
        watch_start(active);
    }
    diag_link_signals();
    diag_link_init(&link, &cfg);
    remembered = link_was_most(link_file);
    link.most_first = remembered && cfg.transport == DIAG_AUTO;
    sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) { close(active); return 1; }
    memset(&dest, 0, sizeof dest);
    dest.sin_family = AF_INET;
    dest.sin_port = htons((uint16_t)udp_port);
    inet_pton(AF_INET, "127.0.0.1", &dest.sin_addr);
    while (diag_running && getppid() == parent && (!cycles || count < cycles) && !diag_link_lost(&link)) {
        struct taxi_frame f;
        const uint64_t start = bd_mono_ms();
        uint64_t elapsed;
        int kph = -1, rpm = -1, status = TAXI_LINK_DOWN, rc = 0;
        memset(&f, 0, sizeof f);
        f.mode = TAXI_MODE_UNKNOWN;
        int busy = 0;
        if (link_up_wait(&link, &busy)) {
            rc = read_speed(&link, &kph, &status);
            if (rc == 0 && status == TAXI_LINK_OK) {
                if (rpm_due(start, rpm_asked, last_rpm, kph, last_kph)) { last_rpm = read_rpm(&link); rpm_asked = start; }
                rpm = last_rpm;
            }
            if (rc == -1) { status = TAXI_LINK_DOWN; kph = -1; }
            /* Give the link back after every cycle: a waiting app does not have to wait out our pause. */
            if (!diag_link_on_most(&link)) diag_link_drop(&link);
        } else if (busy) {
            status = TAXI_LINK_BUSY;
        }
        last_kph = status == TAXI_LINK_OK ? kph : -1;
        if (status == TAXI_LINK_OK && !noted) {                          /* written once a run, and only when it changed */
            const int most = diag_link_on_most(&link);
            if (most != remembered) link_remember(link_file, most);
            noted = 1;
        }
        f.transport = diag_link_on_most(&link) ? TAXI_VIA_MOST : status == TAXI_LINK_OK || status == TAXI_LINK_REFUSED ? TAXI_VIA_HSFZ : TAXI_VIA_NONE;
        f.sampled_ms = bd_mono_ms();
        f.kph = kph;
        f.rpm = rpm;
        f.probe_pct = watch ? watch_report() : -1;
        f.cf0 = watch_cf0;
        f.gear = watch_gear;
        f.program = watch_program;
        f.mode = taxi_mode_from_cf0(watch_cf0);
        f.status = status;
        if (sendto(sock, &f, sizeof f, 0, (struct sockaddr *)&dest, sizeof dest) != (ssize_t)sizeof f) break;
        diag_link_tick(&link);
        ++count;
        if (remembered && !noted && count == LINK_FORGET_CYCLES) {       /* the next start tries the gateway first again */
            remove(link_file);
            remembered = 0;
        }
        elapsed = bd_mono_ms() - start;
        if (diag_running && elapsed < interval) poll(0, 0, (int)(interval - elapsed));
    }
    lost = diag_link_lost(&link);
    if (watch) { watch_stop(); probe_write("most watch stop"); }
    diag_link_close(&link);
    close(sock);
    close(active);
    return lost ? 1 : 0;
}
