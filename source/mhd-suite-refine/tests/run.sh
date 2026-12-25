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
F="-std=c99 -include stddef.h -O2 -Wall -Wextra -I$C"
gcc $F -Dmain=mhd_maps_main -c $W/mhd_maps_worker.c -o $O/mhd_maps_worker.o
gcc $F -Dmain=engine_codes_main -c $W/engine_codes_worker.c -o $O/engine_codes_worker.o
gcc $F $W/dme_worker.c $O/mhd_maps_worker.o $O/engine_codes_worker.o $C/gauge_core.c $C/diag_link.c $C/most/*.c -lm -ldl -o $O/mhd-maps-host
python3 test_dme_worker.py $O/mhd-maps-host
python3 test_resources.py
g++ -std=gnu++98 -Wall -Wextra -Werror -fno-exceptions -fsyntax-only -I$C -I../src/sdk ../src/mhd_maps.cpp
