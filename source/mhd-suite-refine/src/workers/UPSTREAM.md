# Workers (v1.5.4)

`mhd_maps_worker.c`, `exhaust_flap_worker.c` and the files they need in `../common/` (`diag_link.*`, `gauge_core.*`,
`diagnostic_lease.h`, `gauge_coexistence.h`, `boost_signals.def`, `most/`) are copied unchanged from
[inotbarnacle/iDriveDeck](https://github.com/inotbarnacle/iDriveDeck) `source/fullscreen/native/telemetry` at commit
`9ded3910ca77d628ebe381e95cbb7adb0c78738d` (the same copy as `ddu/fullscreen`), MIT License (`../../LICENSE`).

`build_refine_docker.sh` builds them as `mhd-maps-qnx` and `exhaust-flap-worker-qnx` and puts them into `MhdMaps/`,
so MHD+ Suite Refine runs on a car without iDriveDeck. They use the same diagnostic lease as iDriveDeck's decks, so
both can be installed together.

v1.6.0: `engine_codes_worker.c` and `../common/dme_descriptions.h` come unchanged from the same commit (through `ddu/fullscreen`).
`dme_worker.c` is ours: it puts the map and the fault code worker into one `mhd-maps-qnx`, because the updater of
v1.5.6 and earlier refuses packages with a file it does not know.
