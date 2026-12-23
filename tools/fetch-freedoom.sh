#!/bin/sh
# Download the pinned Freedoom release (BSD-3-Clause) and extract freedoom1.wad.
# We never ship or use id Software's commercial WADs.
set -eu
OUT="${1:-build}"
VER="0.13.0"
SHA256="3f9b264f3e3ce503b4fb7f6bdcb1f419d93c7b546f4df3e874dd878db9688f59"
URL="https://github.com/freedoom/freedoom/releases/download/v${VER}/freedoom-${VER}.zip"
mkdir -p "$OUT"
TMP="$(mktemp -d)"
trap 'rm -rf "$TMP"' EXIT
curl -fsSL -o "$TMP/freedoom.zip" "$URL"
echo "${SHA256}  $TMP/freedoom.zip" | sha256sum -c -
unzip -q -j "$TMP/freedoom.zip" "freedoom-${VER}/freedoom1.wad" "freedoom-${VER}/COPYING.txt" -d "$TMP"
mv "$TMP/freedoom1.wad" "$OUT/freedoom1.wad"
mv "$TMP/COPYING.txt" "$OUT/FREEDOOM-COPYING.txt"
echo "Freedoom ${VER} -> $OUT/freedoom1.wad"
