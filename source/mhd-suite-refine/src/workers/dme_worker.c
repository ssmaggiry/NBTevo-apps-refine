/* mhd-maps-qnx since v1.6.0: the map / Max Cooling worker and the engine fault code worker in one program.
 * The updater of v1.5.6 and earlier refuses a package that lists a file it does not know, so the fault code worker
 * could not come as a file of its own. Both sources stay unchanged; the build renames their main(). */
#include <string.h>

int mhd_maps_main(int argc, char **argv);
int engine_codes_main(int argc, char **argv);

int main(int argc, char **argv) {
    int i;
    for (i = 1; i < argc; ++i)
        if (!strcmp(argv[i], "--codes") || !strcmp(argv[i], "--clear")) return engine_codes_main(argc, argv);
    return mhd_maps_main(argc, argv);
}
