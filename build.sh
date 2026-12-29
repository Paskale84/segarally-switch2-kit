#!/bin/bash
# Sega Rally Vulkan for Switch 2. Needs git and Docker (WSL or Linux).
# Usage:  bash build.sh /path/to/srally_revb.zip
set -e
ROM="${1:-srally_revb.zip}"
if [ ! -f "$ROM" ]; then echo "ROM not found: $ROM"; echo "Usage: bash build.sh /path/to/srally_revb.zip"; exit 1; fi
ROM="$(realpath "$ROM")"
cd "$(dirname "$0")"
SRC=work/sega-rally
REV=e258a2d0a17cc6713082198e5b83db2cfe3ae93c
STAMP="$REV $(cksum < switch2.patch)"
if [ "$(cat work/.source 2>/dev/null)" != "$STAMP" ]; then
  echo "[1/4] Downloading sega-rally-recomp"
  rm -rf "$SRC"; mkdir -p work
  git clone -q https://github.com/LaurentGarcia/sega-rally-recomp "$SRC"
  git -C "$SRC" checkout -q "$REV"
  git -C "$SRC" apply "$PWD/switch2.patch"
  echo "$STAMP" > work/.source
fi
mkdir -p out
[ "$ROM" -ef work/rom.zip ] || cp "$ROM" work/rom.zip
echo "[2/4] Preparing the toolchain (a few minutes the first time)"
docker build -q -t segarally-vk-switch2 . > /dev/null
docker run --rm -v "$PWD:/kit" -w /kit segarally-vk-switch2 bash /kit/compile.sh
