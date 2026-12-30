#!/bin/sh
# Host tests for the log and USB-update modules (Linux/WSL, gcc).
set -eu
cd "$(dirname "$0")"
gcc -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -I../src/common test_mhd_log.c ../src/common/mhd_log.c -o /tmp/test_mhd_log
gcc -std=c99 -D_POSIX_C_SOURCE=200809L -DMHD_UPDATE_TESTING -Wall -Wextra -Werror -I../src/common \
    test_mhd_update.c ../src/common/mhd_update.c ../src/common/mhd_log.c -o /tmp/test_mhd_update
/tmp/test_mhd_log
/tmp/test_mhd_update
# v1.6.0: engine fault codes
C=../src/common; W=../src/workers; O=/tmp/mhd-tests; mkdir -p $O
gcc -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -I$C test_mhd_codes.c $C/mhd_codes.c $C/mhd_log.c -o $O/test_mhd_codes
$O/test_mhd_codes
gcc -std=c99 -Wall -Wextra -Werror -I$C test_mhd_preview.c -o $O/test_mhd_preview
$O/test_mhd_preview
gcc -std=c99 -D_XOPEN_SOURCE=700 -Wall -Wextra -Werror -I$C test_mhd_logging.c -o $O/test_mhd_logging
$O/test_mhd_logging
F="-std=c99 -include stddef.h -O2 -Wall -Wextra -I$C"
gcc $F -Dmain=mhd_maps_main -c $W/mhd_maps_worker.c -o $O/mhd_maps_worker.o
gcc $F -Dmain=engine_codes_main -c $W/engine_codes_worker.c -o $O/engine_codes_worker.o
gcc $F $W/dme_worker.c $O/mhd_maps_worker.o $O/engine_codes_worker.o $C/gauge_core.c $C/diag_link.c $C/most/*.c -lm -ldl -o $O/mhd-maps-host
python3 test_dme_worker.py $O/mhd-maps-host
python3 test_resources.py
for f in mhd_codes mhd_log mhd_update; do gcc -std=c99 -D_XOPEN_SOURCE=700 -w -I$C -c $C/$f.c -DMHD_DATA_DIR='"/tmp/mhd-tests/data"' -o $O/p_$f.o; done
g++ -std=gnu++98 -Wall -Wextra -Wno-format-truncation -Ifake -I$C -DMHD_DATA_DIR='"/tmp/mhd-tests/data"' -DMHD_LOGGING_FILE='"/tmp/mhd-tests/logging"' \
    test_mhd_plugin.cpp $O/p_mhd_codes.o $O/p_mhd_log.o $O/p_mhd_update.o -lpthread -o $O/test_mhd_plugin
$O/test_mhd_plugin
g++ -std=gnu++98 -Wall -Wextra -Werror -fno-exceptions -fsyntax-only -I$C -I../src/sdk ../src/mhd_maps.cpp
