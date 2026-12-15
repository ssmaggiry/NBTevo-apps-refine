/* most_watch: the change tracker that decides which MOST replies reach probe.log. */
#define _POSIX_C_SOURCE 200809L
#include "most/most_watch.h"
#include <stdio.h>
#include <string.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

int main(void) {
    static const uint16_t fkts[] = {0x228, 0xCEC};
    struct mw_table t;
    char line[160];
    const uint8_t comfort[] = {0x01, 0x00}, sport[] = {0x02, 0x00}, big[40] = {0xAB};
    mw_table_init(&t, 0x05, 0x00, fkts, 2);
    CHECK(mw_table_note(&t, 0xCEC, 0xC, comfort, 2, line, sizeof line));        /* first value: logged */
    CHECK(!strcmp(line, "MOST 05.00 fkt=CEC op=C len=2 p=0100"));
    CHECK(!mw_table_note(&t, 0xCEC, 0xC, comfort, 2, line, sizeof line));       /* same again: quiet */
    CHECK(mw_table_note(&t, 0xCEC, 0xC, sport, 2, line, sizeof line) && strstr(line, "p=0200"));
    CHECK(mw_table_note(&t, 0xCEC, 0xF, sport, 2, line, sizeof line) && strstr(line, "op=F"));   /* an Error */
    CHECK(!mw_table_note(&t, 0x999, 0xC, sport, 2, line, sizeof line));         /* not watched */
    CHECK(mw_table_note(&t, 0x228, 0xC, big, sizeof big, line, sizeof line));
    CHECK(strstr(line, "len=40") && strstr(line, "...") && strlen(line) < sizeof line);
    CHECK(!mw_table_note(&t, 0x228, 0xC, big, sizeof big, line, sizeof line));
    if (failures) { fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    puts("test_most_watch: OK");
    return 0;
}
