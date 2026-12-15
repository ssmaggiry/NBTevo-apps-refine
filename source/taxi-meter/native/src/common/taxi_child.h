/* taxi_child.h - is the speed worker still running? (v1.6.1)
 *
 * On the car, waitpid() for the worker answers ECHILD even while it runs: HmiMain3D reaps its children itself.
 * v1.4-v1.6.0 took that as "ended", started a new worker every second (which found the first one running and quit),
 * and lost track of the first one. Here ECHILD is only an "ask again": the worker counts as gone when the system no
 * longer has that process (kill(pid, 0) -> ESRCH), or when it has not sent a frame for a while (silent: a process
 * number reused by something else is then never taken for the worker). */
#ifndef TAXI_CHILD_H
#define TAXI_CHILD_H

#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <sys/types.h>
#include <sys/wait.h>

enum { TAXI_CHILD_REAPED_ELSEWHERE = -1, TAXI_CHILD_SILENT = -2 };

/* 1 = gone (*how: the wait status, or TAXI_CHILD_REAPED_ELSEWHERE / TAXI_CHILD_SILENT); 0 = still running. */
static inline int taxi_child_gone(pid_t pid, int silent, int *how) {
    int status = 0;
    pid_t r = waitpid(pid, &status, WNOHANG);
    if (r == pid) { *how = status; return 1; }
    if (r == 0) return 0;
    if (errno != ECHILD) return 0;                                  /* EINTR and the like: next time */
    if (kill(pid, 0) != 0 && errno == ESRCH) { *how = TAXI_CHILD_REAPED_ELSEWHERE; return 1; }
    if (silent) { *how = TAXI_CHILD_SILENT; return 1; }
    return 0;
}

static inline void taxi_child_describe(int how, char *out, unsigned size) {
    if (how == TAXI_CHILD_REAPED_ELSEWHERE) snprintf(out, size, "ended");
    else if (how == TAXI_CHILD_SILENT) snprintf(out, size, "sent nothing for 15 s");
    else if (WIFEXITED(how) && WEXITSTATUS(how) == 3) snprintf(out, size, "another speed worker already runs");
    else if (WIFEXITED(how)) snprintf(out, size, "exit code %d", WEXITSTATUS(how));
    else if (WIFSIGNALED(how)) snprintf(out, size, "signal %d", WTERMSIG(how));
    else snprintf(out, size, "status %d", how);
}

#endif
