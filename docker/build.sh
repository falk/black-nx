#!/bin/bash
# Build the playable Switch NRO from a clean checkout and a USA default.xbe.
set -euo pipefail
REPO=$(cd "$(dirname "$0")/.." && pwd)
cd "$REPO"
if [[ ! -f assets/default.xbe || ! -s assets/default.xbe ]]; then
    echo "Missing assets/default.xbe. Copy default.xbe from your extracted USA disc into $REPO/assets/ and rerun docker/build.sh." >&2
    exit 1
fi
if ! head -c 4 assets/default.xbe | grep -qx XBEH; then
    echo "Expected an Xbox executable at assets/default.xbe. Extract default.xbe from the USA disc first." >&2
    exit 1
fi
JOBS=${JOBS:-4}
if [[ ! $JOBS =~ ^[1-9][0-9]*$ ]]; then
    echo "JOBS must be a positive integer." >&2
    exit 2
fi
if ! security=$(docker info --format '{{json .SecurityOptions}}'); then
    echo "Start Docker and check that 'docker info' works in this shell." >&2
    exit 1
fi
# In rootless Docker, container root maps to the user running the daemon.
user="$(id -u):$(id -g)"
if [[ $security == *rootless* ]]; then user=0:0; fi

# Use this build's image even when other checkouts share the Docker daemon.
mkdir -p out/docker/generated out/switch-deko
docker build --build-arg JOBS="$JOBS" --iidfile out/docker/builder.id \
    -t black-nx-builder:local -f docker/Dockerfile .
image=$(cat out/docker/builder.id)
layers=$(docker image inspect --format '{{json .RootFS.Layers}}' "$image")

# Keep native CMake caches and any host generated/ symlink out of the container.
inputs=()
for path in config src switch tools assets/default.xbe; do
    inputs+=(-v "$REPO/$path:/work/$path:ro")
done
docker run --rm --network none --user "$user" "${inputs[@]}" \
    -v "$REPO/out/docker/generated:/work/generated" \
    -v "$REPO/out/switch-deko:/work/out/switch-deko" \
    -e JOBS="$JOBS" -e DEBUG -e PROFILE -e PROF -e RENDER_THREAD \
    -e SWITCH_TOOLCHAIN="$layers" "$image" bash -ec '
    # The recompiler leaves unchanged files untouched, so mtimes cannot
    # tell us if the inputs changed or if part of the translation is missing.
    stamp=generated/translation.sha256
    bash switch/recomp.sh -c -s /opt/xbe-sdk -t /opt/tools/xbe_recomp
    if [[ ! -s $stamp ]] || ! sha256sum --check --status "$stamp" 2>/dev/null; then
        echo "Translating assets/default.xbe..."
        if ! bash switch/recomp.sh -s /opt/xbe-sdk -t /opt/tools/xbe_recomp > /tmp/translation.log 2>&1; then
            cat /tmp/translation.log >&2
            echo "Translation failed. Check that assets/default.xbe is from the USA release. Keep config/game.toml in place." >&2
            exit 1
        fi
        sha256sum assets/default.xbe generated/game.toml tools/mmx2c.py switch/recomp.sh \
            /opt/tools/recompiler.cmake /opt/tools/xbe_recomp generated/game/*.{h,cpp,inc} > "$stamp.tmp"
        mv "$stamp.tmp" "$stamp"
    fi
    echo "Building black.nro with $JOBS parallel jobs..."
    bash switch/build.sh -s /opt/xbe-sdk'
echo "Built $REPO/out/switch-deko/black.nro"
