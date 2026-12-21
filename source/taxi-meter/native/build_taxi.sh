#!/bin/sh
# nbt evo _taxi mod ver 1.0 - QNX build. Needs QNX SDP 6.5 (ARM GCC 4.4.2) and the two framework
# libraries copied from the head unit into native/frameworks/ (see frameworks/README.txt).
#   sh native/build_taxi.sh
# Result: deploy/TaxiMeter/ (libTaxiMeter.so, shift-deck-qnx, XML, manifest, images) + deploy/SHA256SUMS
# Compiler flags are the same ones iDriveDeck's build.sh uses for its plugins and workers.
set -eu
cd "$(dirname "$0")"
export QNX_HOST="${QNX_HOST:-/opt/qnx650/host/linux/x86}"
export QNX_TARGET="${QNX_TARGET:-/opt/qnx650/target/qnx6}"
export QNX_CONFIGURATION="${QNX_CONFIGURATION:-/etc/qnx}"
frameworks="${NBTEVO_FRAMEWORKS_DIR:-$PWD/frameworks}"
runtime="${NBTEVO_RUNTIME_DIR:-$PWD/runtime}"
for lib in libAppFramework.A.so libCoreFramework.A.so; do
    test -f "$frameworks/$lib" || { echo "Missing head-unit library: $frameworks/$lib (see frameworks/README.txt)" >&2; exit 1; }
done
export PATH="$QNX_HOST/usr/bin:$PATH"
command -v qcc >/dev/null 2>&1 || { echo "qcc not found: install QNX SDP 6.5 or set QNX_HOST" >&2; exit 1; }
mkdir -p out
for pair in libm.so:libm.so.2 libsocket.so:libsocket.so.3 libstdc++.so:libstdc++.so.6; do
    name=${pair%:*}
    versioned=${pair#*:}
    if test -f "$runtime/$versioned"; then ln -sf "$runtime/$versioned" "out/$name"; fi
done
ntoarm-gcc -dumpversion
ntoarm-gcc -dumpmachine
c() { qcc -V4.4.2,gcc_ntoarmv7le -Wc,-std=c99 -include stddef.h -mno-unaligned-access -Wall -Wextra -Werror "$@"; }
cxx() { qcc -V4.4.2,gcc_ntoarmv7le_gpp -lang-c++ -Wc,-std=gnu++98 -D_QNX_SOURCE -mno-unaligned-access -Wall -Wextra -Werror "$@"; }

c -Isrc/common -O2 -fPIC -c src/common/gauge_core.c -o out/core.o
c -Isrc/common -O2 -fPIC -c src/common/taxi_meter.c -o out/taxi_meter.o
c -Isrc/common -O2 -fPIC -c src/common/taxi_ride.c -o out/taxi_ride.o
c -Isrc/common -O2 -fPIC -c src/common/taxi_log.c -o out/taxi_log.o
c -Isrc/common -O2 -fPIC -c src/common/taxi_update.c -o out/taxi_update.o

# Speed worker: taxi_worker.c (iDriveDeck's diag_link, 1 s polling), installed under the v1.3 name shift-deck-qnx.
c -Isrc/common -Isrc/ipc -Isrc/workers -O2 src/workers/taxi_worker.c out/core.o \
    src/common/diag_link.c src/common/most/*.c -Lout -lm -lsocket -o out/shift-deck-qnx

# Plugin
cxx "-DTAXI_VERSION=\"$(head -n 1 VERSION | tr -d '\r ')\"" -Isrc/common -Isrc/ipc -Isdk -O2 -fno-exceptions -fPIC -shared src/plugins/taxi_deck.cpp out/core.o out/taxi_meter.o out/taxi_ride.o out/taxi_log.o out/taxi_update.o \
    "$frameworks/libAppFramework.A.so" "$frameworks/libCoreFramework.A.so" -Lout -lm -lsocket \
    -Wl,--allow-shlib-undefined -Wl,-soname,libTaxiMeter.so -o out/libTaxiMeter.so

# Both binaries must be 32-bit little-endian ARM ELF (what the head unit runs).
for b in out/libTaxiMeter.so out/shift-deck-qnx; do
  magic=$(head -c 5 "$b" | od -An -tx1 | tr -d ' \n')
  machine=$(dd if="$b" bs=1 skip=18 count=2 2>/dev/null | od -An -tx1 | tr -d ' \n')
  [ "$magic" = "7f454c4601" ] && [ "$machine" = "2800" ] || { echo "$b is not a 32-bit ARM ELF file" >&2; exit 1; }
done

# Assemble the install folder.
DEPLOY=../deploy
PKG=$DEPLOY/TaxiMeter
rm -rf "$PKG"; mkdir -p "$PKG"
cp manifests/TaxiMeter.xml manifests/TaxiMeter.manifest manifests/TaxiMeter_ALL_Images.zip "$PKG/"
cp out/libTaxiMeter.so out/shift-deck-qnx VERSION "$PKG/"
chmod 755 "$PKG/shift-deck-qnx"
( cd "$DEPLOY" && for f in TaxiMeter/*; do
    if command -v sha256sum >/dev/null 2>&1; then sha256sum "$f"; else shasum -a 256 "$f"; fi
  done > SHA256SUMS )
cat "$DEPLOY/SHA256SUMS"
rm -rf "$DEPLOY/TaxiMeter_update"
cp ../README_package_ko.txt "$DEPLOY/README_ko.txt"
echo "ready: $(cd "$DEPLOY" && pwd) (TaxiMeter/ + SHA256SUMS: SSH install or USB update as it is)"
