/* Host tests for taxi_update.c: SHA-256, a good update, and every refusal leaving the installed folder alone. */
#define _POSIX_C_SOURCE 200809L
#include "taxi_update.h"

extern int taxi_update_fail_swap;

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static int failures;
#define CHECK(c) do { if (!(c)) { fprintf(stderr, "%s:%d: CHECK(%s)\n", __FILE__, __LINE__, #c); ++failures; } } while (0)

static char base[] = "/tmp/taxiupdXXXXXX";

static void put(const char *path, const char *data, size_t n) {
    FILE *f = fopen(path, "wb");
    if (!f) { perror(path); exit(2); }
    fwrite(data, 1, n, f);
    fclose(f);
}
static void puts_file(const char *path, const char *text) { put(path, text, strlen(text)); }
static int contains(const char *p, const char *needle) {
    char buf[4096]; size_t n; FILE *f = fopen(p, "r");
    if (!f) return 0;
    n = fread(buf, 1, sizeof buf - 1, f); fclose(f); buf[n] = 0;
    return strstr(buf, needle) != 0;
}
static void sh(const char *cmd) { if (system(cmd) != 0) { fprintf(stderr, "failed: %s\n", cmd); exit(2); } }

/* v1.7.2: the folder as the release zip unpacks (any name works) */
#define PKG "taxi-meter-v1.7.2"

/* A package in <base>/mnt/umass1/<dir> with version v, the stick emptied first when fresh; arm=0 makes the plugin an
 * x86 ELF. */
static void add_package(const char *dir, const char *v, int arm, int fresh) {
    char d[400], p[500], elf[52];
    if (fresh) { snprintf(d, sizeof d, "rm -rf %s/mnt", base); sh(d); }
    snprintf(d, sizeof d, "mkdir -p '%s/mnt/umass1/%s/TaxiMeter'", base, dir);
    sh(d);
    snprintf(d, sizeof d, "%s/mnt/umass1/%s/TaxiMeter", base, dir);
    memset(elf, 0, sizeof elf);
    memcpy(elf, "\177ELF\001\001\001", 7);
    elf[16] = 3; elf[18] = 0x28;
    snprintf(p, sizeof p, "%s/shift-deck-qnx", d); put(p, elf, sizeof elf);
    if (!arm) elf[18] = 0x3e;
    snprintf(p, sizeof p, "%s/libTaxiMeter.so", d); put(p, elf, sizeof elf);
    snprintf(p, sizeof p, "%s/TaxiMeter.xml", d); puts_file(p, "<pluginApps>new</pluginApps>\n");
    snprintf(p, sizeof p, "%s/TaxiMeter.manifest", d);
    puts_file(p, "<plugin><name>TaxiMeter</name><config><dependencies><pluginAppConnector><id>150</id>"
                 "</pluginAppConnector></dependencies></config></plugin>\n");
    snprintf(p, sizeof p, "%s/TaxiMeter_ALL_Images.zip", d); puts_file(p, "PK\003\004images");
    snprintf(p, sizeof p, "%s/VERSION", d); puts_file(p, v);
    snprintf(p, sizeof p, "cd '%s/mnt/umass1/%s' && sha256sum TaxiMeter/* > SHA256SUMS", base, dir);
    sh(p);
}
static void make_package(const char *v, int arm) { add_package(PKG, v, arm, 1); }

static void make_installed(void) {
    char p[400];
    snprintf(p, sizeof p, "rm -rf %s/id5 && mkdir -p %s/id5/Plugins/TaxiMeter", base, base);
    sh(p);
    snprintf(p, sizeof p, "%s/id5/Plugins/TaxiMeter/TaxiMeter.xml", base); puts_file(p, "old");
    snprintf(p, sizeof p, "%s/id5/Plugins/TaxiMeter/VERSION", base); puts_file(p, "1.0\n");
}

static taxi_update_result run(char *version, char *detail) {
    char r1[300], r2[300], plugins[300], backups[300], data[300];
    const char *roots[3];
    taxi_update_paths p;
    snprintf(r1, sizeof r1, "%s/fs:usb", base);
    snprintf(r2, sizeof r2, "%s/mnt:umass", base);
    roots[0] = r1; roots[1] = r2; roots[2] = 0;
    snprintf(plugins, sizeof plugins, "%s/id5/Plugins", base);
    snprintf(backups, sizeof backups, "%s/id5/PluginBackups", base);
    snprintf(data, sizeof data, "%s/id5/TaxiMeter", base);
    p.roots = roots; p.plugins = plugins; p.backups = backups; p.data = data; p.stamp = "20261208-160000";
    return taxi_update_from_usb(&p, version, 32, detail, 256);
}

static int still_old(void) {
    char p[400];
    snprintf(p, sizeof p, "%s/id5/Plugins/TaxiMeter/TaxiMeter.xml", base);
    return contains(p, "old");
}

int main(void) {
    char version[32], detail[256], p[400], hex[65];
    if (!mkdtemp(base)) return 2;

    /* SHA-256 known answers */
    snprintf(p, sizeof p, "%s/abc", base); puts_file(p, "abc");
    CHECK(taxi_sha256_file(p, hex) && !strcmp(hex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"));
    snprintf(p, sizeof p, "%s/empty", base); puts_file(p, "");
    CHECK(taxi_sha256_file(p, hex) && !strcmp(hex, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"));
    {   /* a multi-block file, compared with sha256sum */
        char cmd[500], want[65] = {0};
        FILE *f;
        snprintf(cmd, sizeof cmd, "head -c 100003 /dev/urandom > %s/big && sha256sum %s/big > %s/big.sum", base, base, base);
        sh(cmd);
        snprintf(p, sizeof p, "%s/big.sum", base);
        f = fopen(p, "r"); if (f) { if (fread(want, 1, 64, f) != 64) want[0] = 0; fclose(f); }
        snprintf(p, sizeof p, "%s/big", base);
        CHECK(taxi_sha256_file(p, hex) && !strcmp(hex, want));
    }

    /* no stick */
    make_installed();
    CHECK(run(version, detail) == TAXI_UPD_NO_STICK && still_old());

    /* a stick without the folder */
    snprintf(p, sizeof p, "mkdir -p %s/mnt/umass1", base); sh(p);
    CHECK(run(version, detail) == TAXI_UPD_NOT_FOUND && still_old());

    /* a changed file: checksum refused */
    make_package("1.1\n", 1);
    snprintf(p, sizeof p, "%s/mnt/umass1/" PKG "/TaxiMeter/TaxiMeter.xml", base); puts_file(p, "tampered");
    CHECK(run(version, detail) == TAXI_UPD_CHECKSUM && still_old());
    CHECK(strstr(detail, "TaxiMeter.xml") != 0);

    /* a missing file */
    make_package("1.1\n", 1);
    snprintf(p, sizeof p, "%s/mnt/umass1/" PKG "/TaxiMeter/shift-deck-qnx", base); unlink(p);
    CHECK(run(version, detail) == TAXI_UPD_MISSING && still_old());

    /* a list that names a file outside the package */
    make_package("1.1\n", 1);
    snprintf(p, sizeof p, "cd %s/mnt/umass1/" PKG " && echo "
             "'e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855  TaxiMeter/../../evil' >> SHA256SUMS", base);
    sh(p);
    CHECK(run(version, detail) == TAXI_UPD_BAD_LIST && still_old());

    /* not an ARM plugin */
    make_package("1.1\n", 0);
    CHECK(run(version, detail) == TAXI_UPD_NOT_ARM && still_old());

    /* another app's manifest */
    make_package("1.1\n", 1);
    snprintf(p, sizeof p, "cd %s/mnt/umass1/" PKG " && sed -i 's/<id>150</<id>151</' TaxiMeter/TaxiMeter.manifest "
             "&& sha256sum TaxiMeter/* > SHA256SUMS", base);
    sh(p);
    CHECK(run(version, detail) == TAXI_UPD_WRONG_APP && still_old());

    /* a good package: installed, previous version kept, stage gone */
    make_package("1.1\n", 1);
    CHECK(run(version, detail) == TAXI_UPD_OK);
    CHECK(!strcmp(version, "1.1"));
    snprintf(p, sizeof p, "%s/id5/Plugins/TaxiMeter/TaxiMeter.xml", base); CHECK(contains(p, "new"));
    snprintf(p, sizeof p, "%s/id5/PluginBackups/TaxiMeter-20261208-160000/TaxiMeter.xml", base); CHECK(contains(p, "old"));
    snprintf(p, sizeof p, "%s/id5/TaxiMeter/stage", base); CHECK(access(p, F_OK) != 0);
    {
        struct stat st;
        snprintf(p, sizeof p, "%s/id5/Plugins/TaxiMeter/shift-deck-qnx", base);
        CHECK(stat(p, &st) == 0 && (st.st_mode & 0111));
    }

    /* the same package again: the backup gets a new name, nothing is overwritten */
    CHECK(run(version, detail) == TAXI_UPD_OK);
    snprintf(p, sizeof p, "%s/id5/PluginBackups/TaxiMeter-20261208-160000-1/TaxiMeter.xml", base); CHECK(contains(p, "new"));
    /* v1.7.3: the older backup is removed; other apps' backups and other names stay */
    snprintf(p, sizeof p, "%s/id5/PluginBackups/TaxiMeter-20261208-160000", base); CHECK(access(p, F_OK) != 0);
    snprintf(p, sizeof p, "mkdir -p %s/id5/PluginBackups/MhdMaps-20261201-120000 %s/id5/PluginBackups/TaxiMeter-20261101-000000/sub "
             "&& touch %s/id5/PluginBackups/MhdMaps-20261201-120000/a %s/id5/PluginBackups/TaxiMeter-20261101-000000/sub/b", base, base, base, base);
    sh(p);
    CHECK(run(version, detail) == TAXI_UPD_OK && strstr(detail, "2 older backups removed"));
    snprintf(p, sizeof p, "%s/id5/PluginBackups/TaxiMeter-20261101-000000", base); CHECK(access(p, F_OK) != 0);
    snprintf(p, sizeof p, "%s/id5/PluginBackups/TaxiMeter-20261208-160000-1", base); CHECK(access(p, F_OK) != 0);
    snprintf(p, sizeof p, "%s/id5/PluginBackups/TaxiMeter-20261208-160000/TaxiMeter.xml", base); CHECK(contains(p, "new"));  /* the name was free again */
    snprintf(p, sizeof p, "%s/id5/PluginBackups/MhdMaps-20261201-120000/a", base); CHECK(access(p, F_OK) == 0);

    /* v1.7.2: where the package can be on the stick */
    make_installed();                                   /* the old name, as v1.7.1 and before wanted it */
    add_package("TaxiMeter_update", "1.2\n", 1, 1);
    CHECK(run(version, detail) == TAXI_UPD_OK && !strcmp(version, "1.2"));
    make_installed();                                   /* unpacked twice: one folder more */
    add_package("taxi-meter-v1.7.2/taxi-meter-v1.7.2", "1.2.1\n", 1, 1);
    CHECK(run(version, detail) == TAXI_UPD_OK && !strcmp(version, "1.2.1"));
    make_installed();                                   /* unpacked onto the top of the stick */
    add_package(".", "1.2.2\n", 1, 1);
    CHECK(run(version, detail) == TAXI_UPD_OK && !strcmp(version, "1.2.2"));
    make_installed();                                   /* three folders down: not looked at */
    add_package("a/b/c", "1.2.3\n", 1, 1);
    CHECK(run(version, detail) == TAXI_UPD_NOT_FOUND && still_old());
    make_installed();                                   /* several versions: the highest (1.10 > 1.9) */
    add_package("taxi-meter-v1.9.0", "1.9.0\n", 1, 1);
    add_package("Taxi Meter new", "1.10.0\n", 1, 0);
    add_package("TaxiMeter_update", "1.2\n", 1, 0);
    CHECK(run(version, detail) == TAXI_UPD_OK && !strcmp(version, "1.10.0") && strstr(detail, "Taxi Meter new"));
    make_installed();                                   /* the log folder and a folder without SHA256SUMS are skipped */
    add_package("Taxi Meter Log", "9.9\n", 1, 1);
    add_package("logs/Taxi Meter Log", "9.7\n", 1, 1);
    snprintf(p, sizeof p, "mkdir -p %s/mnt/umass1/x/TaxiMeter && echo 9.8 > %s/mnt/umass1/x/TaxiMeter/VERSION", base, base);
    sh(p);
    CHECK(run(version, detail) == TAXI_UPD_NOT_FOUND && still_old());

    /* the swap's second move fails: the previous version goes back, the stage is cleared */
    make_installed();
    make_package("1.3\n", 1);
    taxi_update_fail_swap = 1;
    CHECK(run(version, detail) == TAXI_UPD_SWAP_RESTORED && still_old());
    snprintf(p, sizeof p, "%s/id5/TaxiMeter/stage", base); CHECK(access(p, F_OK) != 0);
    {
        char v[32];
        snprintf(p, sizeof p, "%s/id5/Plugins/TaxiMeter", base);
        taxi_read_version(p, v, sizeof v);
        CHECK(!strcmp(v, "1.0"));
        snprintf(p, sizeof p, "%s/nowhere", base);
        taxi_read_version(p, v, sizeof v);
        CHECK(!strcmp(v, "?"));
    }

    snprintf(p, sizeof p, "rm -rf '%s'", base);
    if (system(p) != 0) fprintf(stderr, "cleanup failed: %s\n", base);
    if (failures) { fprintf(stderr, "%d failure(s)\n", failures); return 1; }
    puts("test_taxi_update: OK");
    return 0;
}
