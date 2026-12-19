# black-nx Switch guide

black-nx is an unofficial Nintendo Switch port of the original Xbox version of **BLACK** (2006).
It builds on [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) and TGP482's [BLACK recompilation](https://github.com/TGP482/BLACK-XBERecomp).

The port translates `default.xbe` to C++ ahead of time, compiles it for Cortex-A57 and links
it with the Xbox runtime and native deko3d renderer as a Horizon NRO. The runtime provides
the Xbox kernel, XDK and Direct3D 8. The renderer translates NV2A draw state for the Switch GPU.

> [!NOTE]
> This project does not include any game files. You need the complete files from your own legally acquired copy of the game, the **USA** release.

## Status

- Controller input, rumble, stereo audio and films.
- Dynamic resolution up to 1280x720, mostly at 60 fps. Performance varies by scene.
- The first visit to a scene can stutter briefly while its shaders compile. After that they are cached on the SD card.

## Installing

1. [Build `black.nro` with Docker](../README.md) from your own copy of the game. Docker is the only supported build method.
2. Arrange the files on your SD card as shown below.
   ```text
   sdmc:/switch/black/black.nro
   sdmc:/switch/black/game/default.xbe
   sdmc:/switch/black/game/data/
   sdmc:/switch/black/game/levels/
   sdmc:/switch/black/game/sound/
   sdmc:/switch/black/game/videos/
   ```
   Copy the **entire extracted disc**, including its other files and folders. A missing film or level file can stop the game at a disc-error screen.
3. Hold **R** while launching any game to open the Homebrew Menu, then start BLACK. Applet mode (the Album) does not have enough memory.

The game creates its shader cache and emulated hard-disk saves under `sdmc:/switch/black/`.

## Controls

**Classic** is the default. Hold both stick clicks and tap **X** for **Modern** or **Y** for **Classic**. The selection persists across launches. Try switching at the main menu so the stick clicks don't activate gameplay actions.

### Modern

| Switch | Action |
|---|---|
| ZL | Hold to aim, release to stop aiming |
| ZR | Fire |
| R | Throw grenade |
| Y | Tap to reload or hold for 0.2 seconds to interact |
| X | Switch weapon |
| B | Crouch |
| A or right stick click | Melee |
| Left stick click | Toggle suppressor on the default layout |
| L | Health pack |

Modern applies during gameplay and leaves your saved layout intact. Menus still use A to confirm and B to go back. In-game prompts may show the original Xbox buttons. It uses the layout's look stick and vertical inversion. The camera has an 8% radial dead zone and a 1.4 response curve. It responds immediately when you move or release the stick. Full deflection turns at 180°/s horizontally and 135°/s vertically before zoom.

To adjust sensitivity, close the game and edit `sdmc:/switch/black/controls.cfg`. The three space-separated numbers select the preset (0 Classic, 1 Modern), normal look multiplier and aim multiplier. For example, `1 1 0.75` selects Modern with the default speeds. Both multipliers accept 0.1 to 4.0. The game also slows the view according to zoom. Delete the file to reset.

### Classic

| Switch | Xbox |
|---|---|
| Left / right stick | Move / look |
| A, B, X, Y | The matching Xbox button labels |
| ZL / ZR | Left / right trigger |
| L / R | White / black button |
| + / − | Start / Back |
| Stick clicks, D-pad | The matching Xbox controls |

### Motion controls

Gyro is off by default. Hold both stick clicks, then tap a D-pad direction.

| Direction | Action |
|---|---|
| Up | Cycle through always on, ZR only, and off |
| Left / right | Decrease / increase sensitivity by 0.5× (default 2×, range 0.5–6×) |
| Down | Reverse vertical motion relative to the game's invert setting |

Changes are saved in `sdmc:/switch/black/motion.cfg`. Delete that file while the game is closed to reset. Handheld mode, the Pro Controller and paired Joy-Cons (right sensor) are supported.

## Run over the network

Install devkitPro’s `nxlink` on your computer. Open the Homebrew Menu on the Switch and press **Y** for the netloader. Replace `<switch-ip>` with the console’s IP address in the command below.

```sh
"$DEVKITPRO/tools/bin/nxlink" -a "<switch-ip>" -s out/switch-deko/black.nro XBE_PERF_STATS=1
```

The game files still need to be on the SD card. `-s` prints the game's log in your terminal. Pass runtime options as `NAME=value` arguments.

At launch, `XBE_SD_LOG=1` enables file logging under `sdmc:/switch/black/logs/` and `XBE_SD_LOG=0` disables it. Network logs through nxlink work either way.

| Option | Effect |
| --- | --- |
| `XBE_PERF_STATS=1` | Enable periodic frame, GPU, audio and clock reports. Off by default. |
| `BLACK_PERF_DIAG=1` | Enable the same reports plus detailed draw capture statistics |
| `BLACK_PROF=1` | Sampling profiler of the game thread, with function names |
| `BLACK_PROF_TABLE=1` | Also stream cumulative instruction counts for `prof_report.py`. Large dumps interrupt sampling. |
| `BLACK_PROF_SLOW=16.67` | Split sampled frames by game-thread CPU time in milliseconds (default 18) |
| `BLACK_SKIP_FILMS=1` | End every film as it starts, except the menu backgrounds |

For combat profiling, generate a matching symbol table with `python3 switch/tools/prof_sym.py out/switch-deko/black.elf out/switch-deko/black.sym` and place it beside the NRO in `sdmc:/switch/black/`. Use `BLACK_PROF=1 BLACK_PROF_SLOW=16.67 BLACK_PERF_DIAG=1`. Every ten seconds the profiler reports mean CPU time and estimated wall time per function for each group. Estimates include waits. Inclusive times overlap. Frames spanning multiple swaps or lasting 100 ms or more are excluded from these groups. Confirm FPS separately with sampling off.

## Developer tests

The optional tests in `tests/` use a native development environment with CMake, Ninja and a C++20 compiler. Run the input test locally with the following commands.

```sh
cmake -S switch/tools -B out/test-tools -G Ninja
g++ -std=c++20 -O2 -Itests/switch_mock -I"$(cat out/test-tools/sdk_dir.txt)/runtime" tests/switch_input_test.cpp switch/headless/switch_input.cpp -o out/switch-input-test && out/switch-input-test
```

## Source layout

| Path | Purpose |
|---|---|
| `config/game.toml` | Recompiler functions, partitions and hooks |
| `docker/` | Docker build environment and `docker/build.sh` |
| `switch/recomp.sh` | Internal script Docker uses to translate the game to C++ |
| `switch/build.sh` | Internal script Docker uses to compile and link the NRO |
| `switch/build-headless.sh` | Renderer-free game-thread benchmark |
| `switch/build-uam.sh` | Patched GLSL-to-DKSH compiler library |
| `switch/headless/` | Horizon entry point, HID, audio, clocks and diagnostics |
| `switch/deko3d/` | NV2A shader translation, shader cache and GPU backend |
| `switch/tools/` | Recompiler build, profiler symbols and reports, test helpers |
| `src/d3d/` | Direct3D 8 for the inlined XDK code and the render thread |
| `src/game/` | Game hooks, native replacements and verification helpers in `hot_*` |
| `tools/` | Build helpers including `mmx2c.py`, which translates the video decoder's IDCTs from `default.xbe` |
| `tests/` | Host tests |

`switch/tools/recompiler.cmake` pins the [SDK fork](https://github.com/falk/XboxXBERecomp).
The Docker build picks up changes to that pin automatically and regenerates
the game C++ when the recompiler or game configuration changes. Build caches
distinguish compile flags and header content. Generated code uses `-ffp-contract=off` to
preserve floating-point operation order.

## Runtime and renderer

Guest memory uses process-code-memory aliases when loader permissions allow,
with a CPU-only fallback. File I/O uses bounce buffers where Horizon services
cannot access guest memory directly. The renderer can read eligible vertices
from GPU-mappable guest RAM when the loader provides a suitable mapping.

Guest render commands are captured and processed by a render thread. Main targets
scale between 960x540 and 1280x720. Smaller glow and shadow targets keep their
guest sizes. The renderer normally averages 15 GPU samples and holds the current
scale between 14.25 and 15.75 ms. Four consecutive samples over the 60 Hz
budget trigger a faster reduction, even across a sampling window boundary.
Depth-alias copies preserve depth for effects such as streetlight shafts.
Translated shaders are compiled with UAM and cached under
`sdmc:/switch/black/shaders`.

The handheld APM profile is `0x92220007`; docked mode uses Horizon's policy.
Actual clock rates are logged because system overrides can replace the request.
Loading-only CPU FastLoad is unsuitable for gameplay because it throttles the GPU.

The render thread's capture compares the title's render state against the copy
last sent, 64 bytes at a time, on every draw. The HLE marks the vertex shader
constant and render/texture stage state pieces it writes (`src/d3d/vsc_dirty.h`),
so only those are compared; `BLACK_VSC_MASK=0` compares every piece as before and
`BLACK_CAPTURE_CHECK=1` compares the clean pieces too and logs any that differ (a
writer the mask misses). Immediate-mode vertices (Begin/End) are packed as the
draw takes them while the push buffer is walked; `BLACK_IM_CHECK=1` also builds
the earlier every-slot form and logs primitives whose packing differs. On the
console the D3D HLE takes no mutex per call: every caller is the title's thread
(the hooks included), and a call from any other thread is logged.

## Performance work

Particles, matrices, collision and culling already emit NEON through vector types
and ordered arithmetic helpers. YUV conversion and index-range scans also use NEON.
The video IDCT remains scalar and is a candidate for exact integer SIMD; it mainly
benefits films. ADPCM's predictor is sequential, although its final conversion can
potentially be vectorized. Measure render-state copies, batching and GPU passes
before assuming another SIMD rewrite will improve combat frame times.

Native replacements must preserve guest registers, memory effects, intermediate
rounding and arithmetic order. Avoid blanket fast-math, FMA contraction and
approximate reciprocals. `EXTRA_CXXFLAGS=-DBLACK_VERIFY_HOT` enables the native
verification harness; codegen differential tests are in the SDK's
`harness/recomp_fuzz`. NaN canonicalization and excluded trials limit what those
tests prove.

## Credits

- [TGP482](https://github.com/TGP482) created the original BLACK recompilation and Xbox XBE Recomp.
- The [CoD4 Switch port](https://github.com/falk/KisakCOD-nx) served as a reference for deko3d and Horizon.
- [portingpete/Black-2006-Recomp](https://github.com/portingpete/Black-2006-Recomp) provided an additional reference.
- [deko3d](https://github.com/devkitPro/deko3d), [UAM](https://github.com/devkitPro/uam) and [libnx](https://github.com/switchbrew/libnx).
- BLACK is © Electronic Arts / Criterion Games. This project is not affiliated with or endorsed by them.
