/* Host test: the fault code worker's text turned into screen rows. */
#include "mhd_codes.h"
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <string.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); ++fails; } } while (0)

int main(void) {
    static mhd_codes c;
    static char many[MHD_CODES_TEXT];
    char a[120], b[120];
    const char *what;
    unsigned i, n;

    mhd_codes_parse("Engine: 5 codes\n100213  status 09\n02FF12  status 08\n120308  status 04\nFFFFFF  status 20\n"
                    "102001  status 01\nMore codes may exist\n", &c);
    CHECK(c.count == 5 && mhd_codes_pages(&c) == 2);
    mhd_codes_head(&c, 0, a, sizeof a); CHECK(!strcmp(a, "Engine: 5 codes  (1/2)"));
    mhd_codes_head(&c, 1, a, sizeof a); CHECK(!strcmp(a, "Engine: 5 codes  (2/2)"));
    mhd_codes_row(&c, 0, 0, a, sizeof a, &what);
    CHECK(!strcmp(a, "100213   Active") && !strncmp(what, "Throttle valve, function", 24));
    mhd_codes_row(&c, 0, 1, a, sizeof a, &what); CHECK(!strcmp(a, "02FF12   Stored"));
    mhd_codes_row(&c, 0, 2, a, sizeof a, &what); CHECK(!strcmp(a, "120308   Pending"));
    mhd_codes_row(&c, 0, 3, a, sizeof a, &what); CHECK(!strcmp(what, "Description unavailable"));
    mhd_codes_row(&c, 1, 0, a, sizeof a, &what); CHECK(!strcmp(a, "102001   Active"));
    mhd_codes_row(&c, 1, 1, a, sizeof a, &what); CHECK(!a[0] && !what[0]);

    mhd_codes_parse("Engine: 0 codes\n", &c);
    CHECK(c.count == 0 && mhd_codes_pages(&c) == 1);
    mhd_codes_head(&c, 0, a, sizeof a); CHECK(!strcmp(a, "Engine: 0 codes"));
    mhd_codes_parse("", &c); CHECK(!strcmp(c.head, "No diagnostic result returned"));

    /* the longest reply the worker sends fits the plugin's buffer */
    n = (unsigned)sprintf(many, "Clear accepted; 1000 engine codes remain\n");
    for (i = 0; i < 6; ++i) n += (unsigned)sprintf(many + n, "step: 14 FFFFFF, extended session -> no valid reply\n");
    for (i = 0; i < 128; ++i) n += (unsigned)sprintf(many + n, "%06X  status 2F\n", i + 1);
    n += (unsigned)sprintf(many + n, "More codes returned; first 128 shown\nMore codes may exist\n");
    CHECK(n < sizeof many);
    mhd_codes_parse(many, &c); CHECK(c.count == 128 && mhd_codes_pages(&c) == 32);

    {   /* every clear result fits two lines of 36 characters */
        static const char *const heads[] = {
            "Clear accepted; 0 engine codes remain", "Clear refused (NRC 22). Try with ignition on, engine off.",
            "Clear refused (NRC 33). The DME requires authorized diagnostics.",
            "Clear rejected by DME (NRC 31)",
            "Clear unconfirmed. Read engine codes before retrying.", "Clear accepted; recheck refused (NRC 21)",
            "Clear acknowledged; recheck unavailable", "Clear refused by the head unit. The DME did not get it.", "Diagnostic gateway unavailable",
            "Diagnostics busy. Wait a moment and try again.", "Diagnostics busy. Try again in a moment.",
            "Clearing engine codes...", "Could not start diagnostics", "Select the button below to read codes"};
        for (i = 0; i < sizeof heads / sizeof heads[0]; ++i) {
            mhd_codes_two_lines(heads[i], a, sizeof a, b, sizeof b);
            if (strlen(a) > 37 || strlen(b) > 36) { printf("FAIL too long: %s | %s\n", a, b); ++fails; }
        }
        mhd_codes_two_lines(heads[1], a, sizeof a, b, sizeof b);
        CHECK(!strcmp(a, "Clear refused (NRC 22)") && !strcmp(b, "Try with ignition on, engine off"));
    }
    {   /* saving to the stick */
        char base[] = "/tmp/mhdcodesXXXXXX", root[64], stick[80], where[320], text[1024], cmd[80];
        const char *roots[2];
        FILE *f;
        CHECK(mkdtemp(base) != 0);
        snprintf(root, sizeof root, "%s:usb", base); roots[0] = root; roots[1] = 0;
        mhd_codes_parse("Reading codes...", &c); CHECK(!mhd_codes_valid(&c));
        mhd_codes_parse("Read rejected (NRC 22)", &c); CHECK(!mhd_codes_valid(&c));
        mhd_codes_parse("Clear accepted; 0 engine codes remain", &c); CHECK(mhd_codes_valid(&c));
        mhd_codes_parse("Clear accepted; 1 engine code remains", &c); CHECK(mhd_codes_valid(&c));
        mhd_codes_parse("Engine: 5 codes\n100213  status 09\n02FF12  status 08\n120308  status 04\nFFFFFF  status 20\n"
                        "102001  status 01\n", &c);
        CHECK(mhd_codes_valid(&c));
        CHECK(mhd_codes_save_usb(&c, 0, "1.6.0_Test", roots, where, sizeof where) == MHD_USB_NO_STICK);
        snprintf(stick, sizeof stick, "%s/usb0", base); mkdir(stick, 0755);
        CHECK(mhd_codes_save_usb(&c, 1798158000, "1.6.0_Test", roots, where, sizeof where) == MHD_USB_OK);
        CHECK(strstr(where, "/usb0/MHD Suite Refine Log/DME_Fault_Code_20261225_092000.txt") != 0);
        f = fopen(where, "rb"); CHECK(f != 0);
        n = f ? (unsigned)fread(text, 1, sizeof text - 1, f) : 0; text[n] = 0; if (f) fclose(f);
        CHECK(strstr(text, "Read: 2026-12-25 09:20:00 (KST)") && strstr(text, "100213  Active   (status 09)  Throttle valve"));
        CHECK(strstr(text, "102001  Active") != 0);   /* past the first page too */
        snprintf(cmd, sizeof cmd, "rm -rf %s", base); CHECK(system(cmd) == 0);
    }
    puts(fails ? "mhd_codes: FAILED" : "mhd_codes: ok");
    return fails != 0;
}
