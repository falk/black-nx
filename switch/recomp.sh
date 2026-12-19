#!/bin/bash
# recomp.sh: generated/game, the C++ of assets/default.xbe (USA), for the Switch builds; run once, and again when the
# SDK's recompiler or config/game.toml changes. Builds xbe_recomp for this machine in out/switch/tools (also the
# toml++ headers the Switch builds use).   -s SDK folder (default pinned fork)
# Docker passes -t with a prebuilt recompiler and its matching -s SDK.
set -e
REPO=$(cd "$(dirname "$0")/.." && pwd)
SDK=
TOOL=
while getopts s:t: opt; do
    case $opt in s) SDK=$OPTARG ;; t) TOOL=$(realpath "$OPTARG") ;; *) sed -n 2,5p "$0"; exit 2 ;; esac
done
if [ -n "$SDK" ]; then SDK=$(realpath "$SDK"); fi
T=$REPO/out/switch/tools
[ -f "$REPO/assets/default.xbe" ] || { echo "no assets/default.xbe: put your own USA game files in assets/"; exit 1; }
unset CC CXX CFLAGS CXXFLAGS LDFLAGS
if [ -z "$TOOL" ]; then
    cmake -S "$REPO/switch/tools" -B "$T" -G Ninja -DCMAKE_BUILD_TYPE=Release -DSDK="$SDK" >/dev/null
    SDK=$(cat "$T/sdk_dir.txt")
    cmake --build "$T"
    TOOL=$T/xbe_recomp
    rm -f "$T/translated-sdk-dir"
elif [ -z "$SDK" ]; then
    echo "Pass the matching SDK with -s when using -t" >&2
    exit 2
fi
cd "$REPO" && "$TOOL" config/game.toml --xdk "$SDK/xdk"
# the XMV decoder's two MMX IDCTs as native bodies (src/game/hot_xmv.cpp), translated from this default.xbe
python3 tools/mmx2c.py assets/default.xbe 2420C8 242535 IdctNative > generated/game/hot_xmv_idct.inc
python3 tools/mmx2c.py assets/default.xbe 242535 242BB7 Idct16Native > generated/game/hot_xmv_idct16.inc
echo "generated $REPO/generated/game"
if [ "$TOOL" = "$T/xbe_recomp" ]; then
    printf '%s\n' "$SDK" > "$T/translated-sdk-dir"
fi
