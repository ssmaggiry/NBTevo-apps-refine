#!/bin/sh
# MHD+ Suite Refine - build with the open QNX 6.5 toolchain image, exactly like the taxi meter
# (no QNX install, no framework files). Run inside WSL2/Linux; the image is built once:
#   git clone https://github.com/luka-dev/qnx65-armv7-toolchain.git ~/qnx65
#   (cd ~/qnx65 && ./host-scripts/qnx-run.sh build 4.9)
#   sh build_refine_docker.sh
# Result:
#   deploy/MhdMaps/          files to copy over Plugins/MhdMaps by WinSCP (first time, from v1.4 or the original)
#   deploy/MhdMaps_update/   put this folder at the top of a USB stick for OPTIONS > USB에서 업데이트 설치
# The iDriveDeck workers (mhd-maps-qnx, exhaust-flap-worker-qnx) are not built here: the installed ones are kept.
set -eu
cd "$(dirname "$0")"                          # mhd-suite-refine, mounted as /src
IMG="${QNX_IMAGE:-qnx65-armv7-toolchain:4.9}"
command -v docker >/dev/null 2>&1 || { echo "docker not found (sudo apt install -y docker.io)" >&2; exit 1; }
docker image inspect "$IMG" >/dev/null 2>&1 || {
  echo "image $IMG missing - build it once: (cd ~/qnx65 && ./host-scripts/qnx-run.sh build 4.9)" >&2; exit 1; }

docker run --rm --platform=linux/amd64 -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" -v "$PWD":/src -w /src "$IMG" sh -eu -c '
T=arm-unknown-nto-qnx6.5.0eabi
GCC=$T-gcc; GXX=$T-g++
$GCC --version | head -1
rm -rf out; mkdir -p out/stubs
CF="-O2 -mno-unaligned-access -Wall -Wextra -Werror"

$GCC -std=c99 -include stddef.h $CF -fPIC -Isrc/common -c src/common/mhd_log.c -o out/mhd_log.o
$GCC -std=c99 -include stddef.h $CF -fPIC -Isrc/common -c src/common/mhd_update.c -o out/mhd_update.o

# Empty stand-ins carrying only the framework sonames (same NEEDED list as the iDriveDeck plugins);
# on the car the real libraries, already loaded by HmiMain3D, are used.
echo "void mhd_stub_unused(void){}" > out/stubs/empty.c
for lib in libAppFramework.A.so libCoreFramework.A.so; do
  $GCC -shared -fPIC out/stubs/empty.c -Wl,-soname,$lib -o out/stubs/$lib
done

VER=$(head -n 1 plugin/VERSION | tr -d "\r ")
$GXX -std=gnu++98 -D_QNX_SOURCE "-DMHD_VERSION=\"$VER\"" $CF -fno-exceptions -fPIC -shared -Isrc/common -Isrc/sdk \
    src/mhd_maps.cpp out/mhd_log.o out/mhd_update.o -Wl,--no-as-needed \
    out/stubs/libAppFramework.A.so out/stubs/libCoreFramework.A.so -lm -lsocket -lstdc++ -lc \
    -Wl,-soname,libMhdMaps.so -o out/libMhdMaps.so
need=$($T-readelf -d out/libMhdMaps.so | sed -n "s/.*Shared library: \[\(.*\)\]/\1/p" | sort | tr "\n" " ")
want="libAppFramework.A.so libCoreFramework.A.so libc.so.3 libm.so.2 libsocket.so.3 libstdc++.so.6 "
[ "$need" = "$want" ] || { echo "NEEDED mismatch: got [$need] want [$want]" >&2; exit 1; }

# Load-safety: the head unit libstdc++ (GCC 4.4) offers at most GLIBCXX_3.4.13 and CXXABI_1.3.3.
echo "== load check =="
bad=0
$T-readelf -h out/libMhdMaps.so | grep -E "Class|Machine"
echo "   NEEDED: $need"
echo "-- framework symbols left for HmiMain3D to resolve: $($T-nm -D -u out/libMhdMaps.so | grep -c "_ZN3bmw" || true)"
$T-nm -D --defined-only out/libMhdMaps.so | grep -q " pluginAppInfo$" && echo "-- pluginAppInfo exported" || { echo "pluginAppInfo missing" >&2; exit 1; }
for v in $($T-readelf -V out/libMhdMaps.so | grep -oE "(GLIBCXX|CXXABI)_[0-9.]+" | sort -u); do
  case "$v" in
    GLIBCXX_3.4|GLIBCXX_3.4.[0-9]|GLIBCXX_3.4.1[0-3]|CXXABI_1.3|CXXABI_1.3.[0-3]) echo "   ok   $v" ;;
    *) echo "   FAIL $v is newer than the head unit libstdc++"; bad=1 ;;
  esac
done
[ $bad = 0 ] || { echo "load check FAILED - do not install; send this output to Claude" >&2; exit 1; }
chown -R "$HOST_UID:$HOST_GID" out
'

# Install folder and USB update package
rm -rf deploy; mkdir -p deploy/MhdMaps deploy/MhdMaps_update/MhdMaps
for d in deploy/MhdMaps deploy/MhdMaps_update/MhdMaps; do
  cp out/libMhdMaps.so plugin/MhdMaps.xml plugin/MhdMaps.manifest plugin/MhdMaps_ALL_Images.zip plugin/VERSION "$d"/
done
(cd deploy/MhdMaps_update && sha256sum MhdMaps/* > SHA256SUMS && sha256sum -c SHA256SUMS)
echo "ready: deploy/MhdMaps (WinSCP) and deploy/MhdMaps_update (USB), version $(head -n 1 plugin/VERSION)"
