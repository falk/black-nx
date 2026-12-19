# Build the tools without the game. Only the files listed in .dockerignore
# enter this build. The user's XBE is mounted later, with networking disabled.
FROM devkitpro/devkita64@sha256:1fc388c3a0d34bd2045a6dadcb1020e069d5f876a187fd705de14b4440c00282

# mmx2c.py needs an objdump that understands i386 even on an ARM host.
RUN apt-get update \
 && apt-get install -y --no-install-recommends clang g++ cmake ninja-build git bison flex python3 python3-mako ca-certificates binutils-multiarch \
 && objdump -i | grep -qw i386 \
 && rm -rf /var/lib/apt/lists/*

ARG JOBS=4
COPY switch/build-uam.sh /opt/uam-build/switch/build-uam.sh
COPY switch/deko3d/uam-library.patch /opt/uam-build/switch/deko3d/uam-library.patch
RUN bash /opt/uam-build/switch/build-uam.sh -o /opt/uam \
 && rm -rf /opt/uam/src/.git /opt/uam/obj /opt/uam/gen

# Use the same SDK pin and dependencies as a native build.
COPY switch/tools/CMakeLists.txt switch/tools/recompiler.cmake /opt/tools/
RUN cmake -S /opt/tools -B /tmp/tools -G Ninja -DCMAKE_BUILD_TYPE=Release \
 && cmake --build /tmp/tools --parallel "$JOBS" --target xbe_recomp \
 && cp /tmp/tools/xbe_recomp /opt/tools/ \
 && mv /tmp/tools/_deps/xbe_sdk-src /opt/xbe-sdk \
 && mv /tmp/tools/_deps/tomlplusplus-src/include /opt/toml \
 && rm -rf /tmp/tools /opt/xbe-sdk/.git

ENV HOME=/tmp UAM=/opt/uam TOML=/opt/toml
WORKDIR /work
