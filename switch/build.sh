#!/bin/bash
# build.sh: black.nro, the game drawn with deko3d (switch/deko3d), the Switch build to play
#   -s SDK folder (default pinned fork)   -g generated code of default.xbe   -o out folder (default out/switch-deko)
#   RENDER_THREAD=1: the renderer on a thread of its own (src/d3d/render_thread.cpp), else on the title's D3D thread
# The headless build (build-headless.sh, null renderer) is the same program but this folder's renderer: generated code
# with clang, host code with devkitA64's GCC, linked by devkitA64 with libnx, deko3d and UAM (build-uam.sh first).
set -e
REPO=$(cd "$(dirname "$0")/.." && pwd)
SDK=""
OUT=$REPO/out/switch-deko; GEN=$REPO/generated/game
while getopts s:g:o: opt; do
    case $opt in s) SDK=$OPTARG ;; g) GEN=$OPTARG ;; o) OUT=$OPTARG ;; *) sed -n 2,5p "$0"; exit 2 ;; esac
done
[ -f "$GEN/x86_func_mapping.cpp" ] && [ -f "$GEN/hot_xmv_idct.inc" ] && [ -f "$GEN/hot_xmv_idct16.inc" ] || { echo "no generated code in $GEN: run switch/recomp.sh"; exit 1; }
: "${DEVKITPRO:?devkitPro is needed}"
UAM=${UAM:-$REPO/out/switch-deko/uam}
[ -f "$UAM/libuam.a" ] || { echo "no $UAM/libuam.a: run switch/build-uam.sh"; exit 1; }
if [ -z "$SDK" ]; then
    SDK=$(cat "$REPO/out/switch/tools/translated-sdk-dir" 2>/dev/null) || SDK=
    [ -f "$SDK/runtime/cpu/x86_ops.h" ] || { echo "Run switch/recomp.sh first or pass -s SDK" >&2; exit 1; }
fi
SDK=$(realpath "$SDK"); GEN=$(realpath "$GEN"); mkdir -p "$OUT"; OUT=$(realpath "$OUT")
A64=$DEVKITPRO/devkitA64; NX=$DEVKITPRO/libnx; H=$SDK/harness; RT=$SDK/runtime; SW=$REPO/switch/headless; DK=$REPO/switch/deko3d
GCCVER=$("$A64/bin/aarch64-none-elf-gcc" -dumpversion)
[ -z "$TOML" ] && [ -d "$REPO/out/switch-deko/toml/include/toml++" ] && TOML=$REPO/out/switch-deko/toml/include
TOML=${TOML:-$REPO/out/switch/tools/_deps/tomlplusplus-src/include}
[ -d "$TOML" ] || { echo "toml++ headers not found: set TOML to tomlplusplus/include"; exit 1; }
JOBS=${JOBS:-$(nproc)}
RTHREAD=${RENDER_THREAD:-1}
unset CC CXX AR CFLAGS CXXFLAGS CPPFLAGS LDFLAGS

COMMON="-std=gnu++20 -O2 -g ${EXTRA_CXXFLAGS:-} -fno-omit-frame-pointer -fPIE -ffunction-sections -fdata-sections -fno-strict-aliasing -ffp-contract=off -D__SWITCH__"
CLANG="clang++ --target=aarch64-none-elf -mcpu=cortex-a57 $COMMON -fno-math-errno -w -nostdinc++
    -isystem $A64/aarch64-none-elf/include/c++/$GCCVER -isystem $A64/aarch64-none-elf/include/c++/$GCCVER/aarch64-none-elf
    -isystem $A64/aarch64-none-elf/include"
GXX="$A64/bin/aarch64-none-elf-g++ -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft $COMMON -fexceptions"
if [ "${PROF:-1}" = 0 ]; then GXX="$GXX -DBLACK_DISABLE_PROF"; fi
# Only explicit diagnostic builds log to SD. Release builds also ship with
# symbols and may include the runtime sampler, so neither implies profiling.
if [[ ${DEBUG:-0} == 1 ]]; then
    GXX="$GXX -DDEBUG=1 -UNDEBUG"
elif [[ ${PROF:-0} == 1 || ${PROFILE:-0} == 1 ]]; then
    GXX="$GXX -DXBE_PROFILE=1"
fi
HOSTINC="-I$REPO/src -I$RT -I$GEN -I$H -I$H/compat -I$SW -I$DK -I$NX/include -I$TOML -DXBE_RAW_VERTICES=1 -DXBE_RENDER_THREAD=$RTHREAD
    -DBLACK_DEKO3D -include $H/compat/windows.h -include $SW/black_compat.h"
UAMINC="-I$UAM/src/source -I$UAM/src/mesa-imported"

# Cache both the compile configuration and headers, so verification flags and
# SDK/header edits cannot silently link stale objects from an earlier build.
# Docker supplies the image layers so a toolchain update also invalidates objects.
gen_key=$({ printf '%s\n' "${SWITCH_TOOLCHAIN:-}$CLANG" "$RT" "$GEN"; find "$RT/cpu" "$GEN" -maxdepth 1 -name '*.h' -type f -print0 | sort -z | xargs -0 sha256sum; } | sha256sum | cut -c1-16)
GENOBJ=$OUT/gen-$gen_key
host_key=$({ printf '%s\n' "${SWITCH_TOOLCHAIN:-}$GXX" "$HOSTINC"; find "$RT" "$REPO/src" "$SW" "$DK" "$H" "$GEN" -type f \( -name '*.h' -o -name '*.inc' \) -print0 | sort -z | xargs -0 sha256sum; } | sha256sum | cut -c1-16)
HOST=$OUT/host-$host_key
mkdir -p "$GENOBJ" "$HOST"

# generated code: an object is rebuilt when its partition is newer
export CLANG RT GEN OUT GENOBJ
generated=("$GEN"/x86_func_mapping.cpp "$GEN"/x86_recomp.*.cpp)
# Link exactly these sources, even if an old build used more partitions.
gen_objects=()
for f in "${generated[@]}"; do
    name=${f##*/}
    gen_objects+=("$GENOBJ/${name%.cpp}.o")
done
printf '%s\0' "${generated[@]}" | xargs -0 -P "$JOBS" -n 1 sh -c '
    name=${1##*/}
    o="$GENOBJ/${name%.cpp}.o"; [ "$o" -nt "$1" ] && exit 0
    echo "compile $name"
    $CLANG -I"$RT" -I"$GEN" -c "$1" -o "$o.tmp" && mv "$o.tmp" "$o"' sh

# host code: the headless build's sources with this renderer for the null one
SRC="$(ls "$RT"/*/*.cpp | grep -Ev '/runtime/app/|/core/input.cpp|/gpu/(backend_common|d3d11|d3d12|render_thread|shader_builds|spirv|texturedumper|vulkan|vulkan_api).cpp|/audio/xaudio2.cpp|/xdk/d3d8.cpp')
     $RT/app/game_files.cpp
     $(ls "$REPO"/src/*/*.cpp | grep -Ev '/src/(app/game_code|d3d/(backend_common|d3d11|d3d12|fsr|motion|vulkan)|common/(monitor|cursor|mouse_keyboard|gyro|focus_pause|menu|game_files)).cpp' |
       { [ "$RTHREAD" = 1 ] && cat || grep -v /src/d3d/render_thread.cpp; })
     $H/app_headless.cpp $H/reference_renderer.cpp
     $(ls "$SW"/*.cpp) $(ls "$DK"/*.cpp)"
objs=(); compile_jobs=()
for f in $SRC; do
    o=$HOST/$(echo "${f#/}" | tr / _ | sed 's/\.cpp$/.o/'); objs+=("$o")
    # headers of this renderer count for its own sources
    if [ -s "$o" ] && [ "$o" -nt "$f" ]; then
        case $f in "$DK"/*) [ -z "$(find "$DK" -name '*.h' -newer "$o")" ] && continue ;; *) continue ;; esac
    fi
    echo "compile ${f#$REPO/}"
    extra=""; case $f in */shader_cache.cpp) extra=$UAMINC ;; esac
    ( $GXX $HOSTINC $extra -c "$f" -o "$o.tmp" && mv "$o.tmp" "$o" ) &
    compile_jobs+=("$!")
    [ "$(jobs -r | wc -l)" -ge "$JOBS" ] && wait -n
done
for j in "${compile_jobs[@]}"; do wait "$j" || exit 1; done

"$A64/bin/aarch64-none-elf-g++" -specs="$NX/switch.specs" -g -march=armv8-a+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE \
    -Wl,--gc-sections -Wl,--wrap=__cxa_throw -Wl,--wrap=threadCreate -Wl,--wrap=threadClose -Wl,-Map,"$OUT/black.map" "${objs[@]}" "${gen_objects[@]}" "$UAM/libuam.a" \
    -L"$NX/lib" -ldeko3d -lnx -o "$OUT/black.elf"
"$DEVKITPRO/tools/bin/nacptool" --create "Black" "BLACK-XBERecomp" "0.1" "$OUT/black.nacp" >/dev/null
"$DEVKITPRO/tools/bin/elf2nro" "$OUT/black.elf" "$OUT/black.nro" --nacp="$OUT/black.nacp" >/dev/null
echo "built $OUT/black.nro"
