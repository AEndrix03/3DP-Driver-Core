#!/usr/bin/env bash
# Pacchetto da installare: dist/3dp-<piattaforma>.tar.gz (Linux) o .zip (Windows).
#
#   tools/package.sh linux-x64   build-local/3dp     firmware.hex
#   tools/package.sh windows-x64 build-local/3dp.exe firmware.hex
#
# Contenuto (cartella 3dp/): bin/3dp, config/slicer (profilo di PrusaSlicer, cercato accanto a bin),
# firmware/3dp-firmware-uno.hex, lo script di installazione e la guida. I nomi non contengono la
# versione, cosi' ".../releases/latest/download/3dp-linux-x64.tar.gz" punta sempre all'ultima.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
[ $# -eq 3 ] || { echo "usage: tools/package.sh <platform> <executable> <firmware.hex>" >&2; exit 2; }
platform="$1"
exe="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"
hex="$(cd "$(dirname "$3")" && pwd)/$(basename "$3")"
name="3dp-$platform"

stage="$ROOT/dist/stage"
rm -rf "$stage"
mkdir -p "$stage/3dp/bin" "$stage/3dp/config/slicer" "$stage/3dp/firmware"
cp "$exe" "$stage/3dp/bin/"
cp "$ROOT/config/slicer/3dp-prusaslicer.ini" "$stage/3dp/config/slicer/"
cp "$hex" "$stage/3dp/firmware/3dp-firmware-uno.hex"
cp "$ROOT/INSTALL.md" "$ROOT/LICENSE" "$stage/3dp/"

case "$platform" in
    windows-*)
        cp "$ROOT/tools/install.ps1" "$stage/3dp/"
        rm -f "$ROOT/dist/$name.zip"
        (cd "$stage" && zip -qr "$ROOT/dist/$name.zip" 3dp)
        echo "built dist/$name.zip"
        ;;
    *)
        cp "$ROOT/tools/install.sh" "$ROOT/LINUX.md" "$stage/3dp/"
        chmod +x "$stage/3dp/install.sh" "$stage/3dp/bin/3dp"
        tar -C "$stage" -czf "$ROOT/dist/$name.tar.gz" 3dp
        echo "built dist/$name.tar.gz"
        ;;
esac
rm -rf "$stage"
