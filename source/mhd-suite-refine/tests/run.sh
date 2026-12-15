#!/bin/sh
# Host tests for the log and USB-update modules (Linux/WSL, gcc).
set -eu
cd "$(dirname "$0")"
gcc -std=c99 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Werror -I../src/common test_mhd_log.c ../src/common/mhd_log.c -o /tmp/test_mhd_log
gcc -std=c99 -D_POSIX_C_SOURCE=200809L -DMHD_UPDATE_TESTING -Wall -Wextra -Werror -I../src/common \
    test_mhd_update.c ../src/common/mhd_update.c ../src/common/mhd_log.c -o /tmp/test_mhd_update
/tmp/test_mhd_log
/tmp/test_mhd_update
