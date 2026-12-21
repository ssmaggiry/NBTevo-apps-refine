#!/bin/sh
# nbt evo _taxi mod ver 1.0 - build with the open QNX 6.5 toolchain image (no QNX install, no
# framework files). Run inside WSL2/Linux after building the image once:
#   git clone https://github.com/luka-dev/qnx65-armv7-toolchain.git ~/qnx65
#   (cd ~/qnx65 && ./host-scripts/qnx-run.sh build 4.9)
#   sh native/build_taxi_docker.sh
# Result: deploy/TaxiMeter/ + deploy/SHA256SUMS, then a load-safety report.
#
# Why GCC 4.9 (not 8.5): it keeps the pre-GCC-5 C++ ABI the head unit's framework was built with.
# Why no framework files: the bmw::* symbols are left undefined and resolved when HmiMain3D loads the
# plugin (the approach nbtevo-id6-apps uses). NOT yet proven on a car - test in IDEmu first.
set -eu
cd "$(dirname "$0")/.."                      # package root, mounted as /src
IMG="${QNX_IMAGE:-qnx65-armv7-toolchain:4.9}"
command -v docker >/dev/null 2>&1 || { echo "docker not found (sudo apt install -y docker.io)" >&2; exit 1; }
docker image inspect "$IMG" >/dev/null 2>&1 || {
  echo "image $IMG missing - build it once: (cd ~/qnx65 && ./host-scripts/qnx-run.sh build 4.9)" >&2; exit 1; }

# HOST_UID/GID: the container runs as root; its files are handed back to you at the end (else the install-folder step
# below, run as you, cannot write into deploy/).
docker run --rm --platform=linux/amd64 -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" -v "$PWD":/src -w /src "$IMG" sh -eu -c '
T=arm-unknown-nto-qnx6.5.0eabi
GCC=$T-gcc; GXX=$T-g++
$GCC --version | head -1
cd native
rm -rf out; mkdir -p out
CF="-O2 -mno-unaligned-access -Wall -Wextra -Werror"

# Common C (same sources and flags as build_taxi.sh)
$GCC -std=c99 -include stddef.h $CF -fPIC -Isrc/common -c src/common/gauge_core.c -o out/core.o
$GCC -std=c99 -include stddef.h $CF -fPIC -Isrc/common -c src/common/taxi_meter.c -o out/taxi_meter.o
$GCC -std=c99 -include stddef.h $CF -fPIC -Isrc/common -c src/common/taxi_ride.c -o out/taxi_ride.o
$GCC -std=c99 -include stddef.h $CF -fPIC -Isrc/common -c src/common/taxi_log.c -o out/taxi_log.o
$GCC -std=c99 -include stddef.h $CF -fPIC -Isrc/common -c src/common/taxi_update.c -o out/taxi_update.o

# Speed worker
$GCC -std=c99 -include stddef.h $CF -Isrc/common -Isrc/ipc -Isrc/workers src/workers/taxi_worker.c \
    out/core.o src/common/diag_link.c src/common/most/*.c -lm -lsocket -o out/shift-deck-qnx

# Empty stand-ins that carry only the framework sonames, so the plugin records the same NEEDED
# list as the proven iDriveDeck plugins (AppFramework, CoreFramework, m, socket, stdc++, c).
# They hold no BMW code; on the car the real libraries (already loaded by HmiMain3D) are used.
mkdir -p out/stubs
echo "void taxi_stub_unused(void){}" > out/stubs/empty.c
for lib in libAppFramework.A.so libCoreFramework.A.so; do
  $GCC -shared -fPIC out/stubs/empty.c -Wl,-soname,$lib -o out/stubs/$lib
done

# Plugin: bmw::* framework symbols stay undefined (resolved inside HmiMain3D).
VER=$(head -n 1 VERSION | tr -d "\r ")
$GXX -std=gnu++98 -D_QNX_SOURCE "-DTAXI_VERSION=\"$VER\"" $CF -fno-exceptions -fPIC -shared -Isrc/common -Isrc/ipc -Isdk \
    src/plugins/taxi_deck.cpp out/core.o out/taxi_meter.o out/taxi_ride.o out/taxi_log.o out/taxi_update.o -Wl,--no-as-needed \
    out/stubs/libAppFramework.A.so out/stubs/libCoreFramework.A.so -lm -lsocket -lstdc++ -lc \
    -Wl,-soname,libTaxiMeter.so -o out/libTaxiMeter.so
need=$($T-readelf -d out/libTaxiMeter.so | sed -n "s/.*Shared library: \[\(.*\)\]/\1/p" | sort | tr "\n" " ")
want="libAppFramework.A.so libCoreFramework.A.so libc.so.3 libm.so.2 libsocket.so.3 libstdc++.so.6 "
[ "$need" = "$want" ] || { echo "NEEDED mismatch: got [$need] want [$want]" >&2; exit 1; }

# Load-safety report. The head unit has libstdc++.so.6.0.13 (GCC 4.4): it offers at most
# GLIBCXX_3.4.13 and CXXABI_1.3.3. Anything newer means the plugin will not load.
echo "== load check =="
bad=0
for f in out/libTaxiMeter.so out/shift-deck-qnx; do
  echo "-- $f"
  $T-readelf -h "$f" | grep -E "Class|Machine"
  echo "   NEEDED: $($T-readelf -d "$f" | sed -n "s/.*Shared library: \[\(.*\)\]/\1/p" | tr "\n" " ")"
  for v in $($T-readelf -V "$f" | grep -oE "(GLIBCXX|CXXABI)_[0-9.]+" | sort -u); do
    case "$v" in
      GLIBCXX_3.4|GLIBCXX_3.4.[0-9]|GLIBCXX_3.4.1[0-3]|CXXABI_1.3|CXXABI_1.3.[0-3]) echo "   ok   $v" ;;
      *) echo "   FAIL $v is newer than the head unit libstdc++"; bad=1 ;;
    esac
  done
done
echo "-- framework symbols left for HmiMain3D to resolve: $($T-nm -D -u out/libTaxiMeter.so | grep -c "_ZN3bmw" || true)"
[ $bad = 0 ] || { echo "load check FAILED - do not install; send this output to Claude" >&2; exit 1; }

# Assemble the install folder (same layout as build_taxi.sh)
cd ..
rm -rf deploy/TaxiMeter deploy/TaxiMeter_update; mkdir -p deploy/TaxiMeter
cp native/manifests/TaxiMeter.xml native/manifests/TaxiMeter.manifest native/manifests/TaxiMeter_ALL_Images.zip deploy/TaxiMeter/
cp native/out/libTaxiMeter.so native/out/shift-deck-qnx native/VERSION deploy/TaxiMeter/
chmod 755 deploy/TaxiMeter/shift-deck-qnx
(cd deploy && sha256sum TaxiMeter/* > SHA256SUMS && cat SHA256SUMS)
cp README_package_ko.txt deploy/README_ko.txt
# v1.7.2: deploy/ itself is the package (TaxiMeter/ + SHA256SUMS + README_ko.txt): the same folder goes over SSH
# (TaxiMeter/ only) or onto a USB stick as it is, then 택시 화면 > OPTIONS > 설정 > USB에서 업데이트 설치.
echo "ready: deploy/ (TaxiMeter/ + SHA256SUMS), version $(cat native/VERSION)"
[ -n "${HOST_UID:-}" ] && chown -R "$HOST_UID:${HOST_GID:-$HOST_UID}" deploy native/out 2>/dev/null || true
'
