/* taxi_child.h: the car's HmiMain3D reaps the plugin's children itself, so waitpid() answers ECHILD while the
 * worker still runs. A process that is not our child gives the same answer here. */
#define _POSIX_C_SOURCE 200809L
#include "taxi_child.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static void nap(long ms) { struct timespec t = {ms / 1000, (ms % 1000) * 1000000L}; nanosleep(&t, 0); }

/* A process that runs for ms milliseconds and is not our child (its parent exits at once). */
static pid_t stranger(long ms) {
    int fd[2];
    pid_t mid, pid = -1;
    if (pipe(fd) != 0) exit(2);
    mid = fork();
    if (mid == 0) {
        pid_t g = fork();
        if (g == 0) { close(fd[0]); close(fd[1]); nap(ms); _exit(0); }
        if (write(fd[1], &g, sizeof g) != (ssize_t)sizeof g) _exit(1);
        _exit(0);
    }
    close(fd[1]);
    if (read(fd[0], &pid, sizeof pid) != (ssize_t)sizeof pid) exit(2);
    close(fd[0]);
    waitpid(mid, 0, 0);
    return pid;
}

int main(void) {
    int how = 0;
    char why[64];
    pid_t p = stranger(600);
    CHECK(!taxi_child_gone(p, 0, &how));                          /* ECHILD, but it runs: keep it */
    CHECK(taxi_child_gone(p, 1, &how) && how == TAXI_CHILD_SILENT);
    nap(1200);
    {   /* gone once whoever reaps it has done so; a zombie left by a lazy init counts as gone once it is silent */
        int i, gone = 0;
        for (i = 0; i < 30 && !(gone = taxi_child_gone(p, 0, &how)); ++i) nap(100);
        if (gone) CHECK(how == TAXI_CHILD_REAPED_ELSEWHERE);
        else {
            char path[64], stat[256] = "";
            FILE *f;
            snprintf(path, sizeof path, "/proc/%d/stat", (int)p);
            if ((f = fopen(path, "r"))) { if (!fgets(stat, sizeof stat, f)) stat[0] = 0; fclose(f); }
            CHECK(strstr(stat, ") Z ") != 0);                     /* only a zombie may still answer kill(pid, 0) */
            CHECK(taxi_child_gone(p, 1, &how) && how == TAXI_CHILD_SILENT);
            puts("note: the orphan is a zombie here (no reaper); the silent rule covers it");
        }
    }

    p = fork();
    if (p == 0) { nap(300); _exit(3); }
    CHECK(!taxi_child_gone(p, 0, &how));                          /* our own child, still running */
    nap(600);
    CHECK(taxi_child_gone(p, 0, &how) && WIFEXITED(how) && WEXITSTATUS(how) == 3);
    taxi_child_describe(how, why, sizeof why);
    CHECK(strstr(why, "already runs") != 0);
    taxi_child_describe(TAXI_CHILD_SILENT, why, sizeof why);
    CHECK(strstr(why, "15 s") != 0);
    if (failures) { fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    puts("test_taxi_child: OK");
    return 0;
}
