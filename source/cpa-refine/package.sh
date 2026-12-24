#!/bin/sh
# CPA Refine: the release folder, as the other apps (CLAUDE.md "배포 구조"). Run after build.sh (plugin/ built).
#   deploy/CPA_Refine_v<version>/
#     plugin/               the plugin's files and VERSION
#     carplay-advanced.sh   the installer the menu's "Install update from USB" runs (part of the app)
#     VERSION.txt           CPA Refine <version> (the folder mark an installed CPA_own v1.7 looks for)
#     LICENSE, NOTICE       PolyForm Noncommercial 1.0.0 and the authors
#     README_ko.txt         install and update
#     SHA256SUMS            every file above, checked by usb.sh before it installs
# 1.2.0: sh package.sh [<folder label> [<zip label>]]: a mark after the version in the folder's name (ASCII: the head unit names its
# install folder and logs by it) and in the zip's name (only seen on the computer). The stable 1.2.0:
#   sh package.sh _G30_Route_SafeDrive -G30_경로안내_안심주행
# usb.sh reads the version from plugin/VERSION, never from the folder's name. Test builds: "_Test" in VERSION itself (1.2.1_Test),
# so the menu's version row says it too (CLAUDE.md, CPA Refine).
set -eu
cd "$(dirname "$0")"
v=$(cat VERSION)
label=${1:-}
zlabel=${2:-$label}
case "$label" in *[!A-Za-z0-9._-]*) echo "package.sh: the folder label must be ASCII (A-Z a-z 0-9 . _ -)" >&2; exit 1 ;; esac
f=CPA_Refine_v$v$label
z=CPA_Refine_v$v$zlabel.zip
d=deploy/$f
rm -rf "$d"
mkdir -p "$d/plugin"
cp plugin/* "$d/plugin/"
echo "$v" > "$d/plugin/VERSION"
cp carplay-advanced.sh LICENSE NOTICE "$d/"
printf 'CPA Refine %s\n' "$v" > "$d/VERSION.txt"
sed "s/@VERSION@/$v/g" README_ko.txt > "$d/README_ko.txt"
(cd "$d" && find . -type f ! -name SHA256SUMS | sed 's|^\./||' | LC_ALL=C sort | xargs sha256sum > SHA256SUMS)
(cd deploy && rm -f "$z" && zip -qr "$z" "$f")
echo "ready: $d (and deploy/$z), version $v, $(wc -l < "$d/SHA256SUMS") files in SHA256SUMS"
