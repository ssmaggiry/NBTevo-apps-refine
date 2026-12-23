/* v1.8.2: which way diag_link tries first. The MOST tunnel is replaced by the stubs below; the "gateway" is a closed port. */
#define _POSIX_C_SOURCE 200809L
#include "diag_link.h"
#include "most/dsi_client.h"
#include "most/most_link.h"
#include <arpa/inet.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)

static enum most_open_rc open_result;
static int opens;
enum most_open_rc most_open(int ms) { (void)ms; ++opens; return open_result; }
void most_set_running(const volatile sig_atomic_t *r) { (void)r; }
enum most_rc most_request_wait(uint8_t e, const uint8_t *u, size_t n, uint8_t *r, size_t c, size_t *l, unsigned t) {
    (void)e; (void)u; (void)n; (void)r; (void)c; (void)l; (void)t;
    return MOST_TIMEOUT;
}
int most_close(void) { return 0; }
void dsi_client_set_name(const char *name) { (void)name; }

static unsigned closed_port(void) {
    struct sockaddr_in a;
    socklen_t n = sizeof a;
    int fd = socket(AF_INET, SOCK_STREAM, 0);
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(0x7f000001u);
    CHECK(bind(fd, (struct sockaddr *)&a, sizeof a) == 0 && getsockname(fd, (struct sockaddr *)&a, &n) == 0);
    close(fd);
    return ntohs(a.sin_port);
}

/* Calls until the link is up, at most `most` times; the wait between calls is longer than HSFZ's retry pause. */
static int calls_until_up(struct diag_link *l, int most) {
    const struct timespec pause = {0, 320 * 1000000L};
    int n;
    for (n = 1; n <= most; ++n) {
        if (diag_link_up(l)) return n;
        nanosleep(&pause, 0);
    }
    return 0;
}

int main(void) {
    struct diag_link_cfg cfg = {"127.0.0.1", 0, DIAG_AUTO, DIAG_LOOP, "taxideck", 1};
    struct diag_link l;
    cfg.port = closed_port();

    open_result = MOST_UP;                                  /* no memory: MOST after five failed gateway connects */
    diag_link_init(&l, &cfg);
    CHECK(calls_until_up(&l, 8) == 5 && diag_link_on_most(&l) && opens == 1);

    opens = 0;                                              /* MOST worked last: up with the first call */
    diag_link_init(&l, &cfg);
    l.most_first = 1;
    CHECK(diag_link_up(&l) && diag_link_on_most(&l) && opens == 1 && l.hsfz_fails == 0);

    opens = 0; open_result = MOST_NO_SERVER;                /* MOST does not open: one try, then the gateway's turn */
    diag_link_init(&l, &cfg);
    l.most_first = 1;
    CHECK(!diag_link_up(&l) && opens == 1 && !l.most_first && l.hsfz_fails == 0);
    CHECK(!diag_link_up(&l) && opens == 1 && l.hsfz_fails == 1);
    puts("test_diag_link: OK");
    return 0;
}
