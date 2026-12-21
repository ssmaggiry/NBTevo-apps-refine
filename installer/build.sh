#!/bin/sh
# Builds NBTevo-Installer.exe (Windows x64) from Linux, macOS or Windows (Go 1.23+). No internet needed: vendor/ has the libraries.
#   sh build.sh            -> out/NBTevo-Installer.exe
set -e
cd "$(dirname "$0")"
cp ../apps.json apps.json                     # the list built into the exe (used only when GitHub cannot be reached)
rm -rf previews && cp -r ../previews previews       # app screen pictures built into the exe (used only when GitHub cannot be reached)
VER=$(sed -n 's/^var Version = "\(.*\)".*/\1/p' main.go)
mkdir -p out
GOOS=windows GOARCH=amd64 CGO_ENABLED=0 go build -mod=vendor -trimpath -ldflags "-s -w" -o out/NBTevo-Installer.exe .
echo "built out/NBTevo-Installer.exe v$VER"
sha256sum out/NBTevo-Installer.exe 2>/dev/null || shasum -a 256 out/NBTevo-Installer.exe
