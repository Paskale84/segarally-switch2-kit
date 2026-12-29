#!/bin/bash
# runs inside the container
set -eo pipefail
SRC=/kit/work/sega-rally
NATIVE=$SRC/build/switch2
LOG=/kit/work/log; mkdir -p "$LOG"
JOBS=$(nproc); [ "$JOBS" -gt 8 ] && JOBS=8
export PYTHONUNBUFFERED=1
git config --global --add safe.directory '*'
stop() { echo; echo "ERROR during: $1"; echo "---- last lines ----"; tail -n 25 "$LOG/$1.log"; echo "(full log: work/log/$1.log)"; exit 1; }
step() { local n=$1; shift; echo "   - $n"; "$@" > "$LOG/$n.log" 2>&1 || stop "$n"; }

STAMP="$(cat /kit/work/.source) $(cksum < /kit/work/rom.zip)"
if [ "$(cat "$NATIVE/.done" 2>/dev/null)" != "$STAMP" ]; then
  echo "[3/4] Turning the game in your ROMs into C++ (several minutes)"
  rm -rf "$NATIVE"
  cd "$SRC"
  R=/kit/work/rom.zip
  step game      python3 scripts/segarally_recompile.py --roms $R --build-dir "$NATIVE" --jobs "$JOBS" \
                 --seed-profile lift-labels --indexed-dispatch --instruction-boundary-hook --compiler g++
  step geometry  python3 scripts/segarally_tgp.py --roms $R --build-dir "$NATIVE" --compiler g++
  step graphics  python3 scripts/segarally_video.py --roms $R --build-dir "$NATIVE"
  step sounds    python3 scripts/segarally_sound.py --roms $R --build-dir "$NATIVE"
  step audio     python3 scripts/segarally_sound_recompile.py --build-dir "$NATIVE" --timed --max-instructions 1000000 --compiler g++
  echo "$STAMP" > "$NATIVE/.done"
fi

echo "[4/4] Compiling for Switch 2"
OUT=/kit/out/segarally-vk
mkdir -p "$OUT"
cd "$SRC"
step data python3 platform/segarally/stage_data.py --native-build "$NATIVE" --output "$SRC/build/switch2-assets" \
     --instruction-boundary-hook --sound-build "$NATIVE"
mkdir -p "$OUT/assets"
cp "$SRC"/build/switch2-assets/*.bin "$OUT/assets/"
# the fast version is a copy: the original must stay untouched for its own checks
FAST=/kit/work/fast
FSTAMP="$(cat /kit/work/.source) $(cksum < /kit/fast.patch)"
if [ "$(cat "$FAST/.done" 2>/dev/null)" != "$FSTAMP" ]; then
  rm -rf "$FAST"; mkdir -p "$FAST"
  cp -r "$SRC/src" "$FAST/"
  git -C "$FAST" init -q
  step patch git -C "$FAST" apply /kit/fast.patch
  echo "$FSTAMP" > "$FAST/.done"
fi
source "$DEVKITPRO/switch2vars.sh"
step configure aarch64-none-elf-cmake -S /kit/switch2 -B /kit/work/build -DRALLY="$FAST" -DNATIVE="$NATIVE"
step compile   cmake --build /kit/work/build -j "$JOBS"
cp /kit/work/build/segarally-vk.nro "$OUT/"
chmod -R a+rwX /kit/out /kit/work 2>/dev/null || true
echo
echo "DONE. Copy the folder out/segarally-vk into /switch/ on the SD card."
