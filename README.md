# black-nx

An unofficial Nintendo Switch port of the original Xbox version of **BLACK** (2006), made by static recompilation with native hot paths and a native deko3d renderer. The output is a homebrew `.nro`.

It is built on [Xbox XBE Recomp](https://github.com/TGP482/XboxXBE-Recomp) and TGP482's [BLACK recompilation](https://github.com/TGP482/BLACK-XBERecomp). The game's x86 code is translated to C++ ahead of time. The runtime provides the Xbox kernel, XDK and Direct3D 8. The NV2A draw state goes to the Switch GPU through deko3d.

The Switch build uses [falk/XboxXBERecomp](https://github.com/falk/XboxXBERecomp) at the commit in `switch/tools/recompiler.cmake`. Docker picks up changes to that pin automatically.

> [!NOTE]
> This project does not include any game files. You need the complete files from your own legally acquired copy of the game, the **USA** release.

## Status

- Controller input, rumble, stereo audio and films.
- Dynamic resolution up to 1280x720, mostly at 60 fps. Performance varies by scene.
- The first visit to a scene can stutter briefly while its shaders compile. After that they are cached on the SD card.

## Installing

1. Build `black.nro` from your own copy of the game (see [Building](#building)). No builds are distributed.
2. On the SD card, make this layout:
   ```text
   sdmc:/switch/black/black.nro
   sdmc:/switch/black/game/default.xbe
   sdmc:/switch/black/game/data/
   sdmc:/switch/black/game/levels/
   sdmc:/switch/black/game/sound/
   sdmc:/switch/black/game/videos/
   ```
   Copy the **entire extracted disc**, including its other files and folders. A missing film or level file can stop the game at a disc-error screen.
3. Start it from the Homebrew Menu opened through a game: hold **R** while launching any game. Applet mode (the Album) does not have enough memory.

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

## Building

You need Git, Bash, [Docker](https://docs.docker.com/get-docker/) running Linux containers, and **`default.xbe` from your own extracted USA Xbox disc**. That one file is enough to build. Keep the full extracted disc for [installation](#installing).

Use a terminal on Linux or macOS. On Windows, enable Docker Desktop integration for your WSL2 distribution and run all the commands in Bash in your WSL home directory. Check that `docker info` works in your terminal.

The first build needs internet access and several gigabytes of free space for Docker's image and build cache. A clean Linux build also used about 370 MiB in the checkout under `out/`.

Replace `/path/to/your/game` with the directory containing the extracted file.

```sh
git clone https://github.com/falk/black-nx.git BLACK-XBERecomp
cd BLACK-XBERecomp
mkdir -p assets
cp "/path/to/your/game/default.xbe" assets/default.xbe
./docker/build.sh
```

The finished file is **`out/switch-deko/black.nro`**. Follow [Installing](#installing) to copy it and the game files to your SD card.

The first build can take several minutes. Docker prepares the Switch toolchain, recompiler and shader compiler in the `black-nx-builder` image. It then runs a separate container with networking disabled and reads `assets/default.xbe` through a read-only mount. Your game stays out of the image. No separate SDK checkout or translation step is needed.

After updating the repository, rerun `./docker/build.sh`. Docker checks the tool inputs and reuses cached layers. The generated C++ stays in `out/docker/generated/` and compiled objects stay in `out/switch-deko/`.

The default is four parallel jobs. If a compiler is killed because Docker runs out of memory, try `JOBS=2 ./docker/build.sh`.

### Optional build settings

| Command | Effect |
|---|---|
| `./docker/build.sh` | Release build with SD logging off. The sampling profiler is available. |
| `PROF=0 ./docker/build.sh` | Leave out the sampling profiler. |
| `DEBUG=1 ./docker/build.sh` | Debug build with SD logging on. |
| `PROFILE=1 ./docker/build.sh` | Profile build with SD logging on. Explicit `PROF=1` also enables logging. |

These settings also work with the native `switch/build.sh`. At launch, `XBE_SD_LOG=1` enables file logging under `sdmc:/switch/black/logs/` and `XBE_SD_LOG=0` disables it. Network logs through nxlink work either way.

### Run over the network

For quick testing with devkitPro's `nxlink` installed on the host, open the Homebrew Menu, press **Y** for the netloader, then run

```sh
$DEVKITPRO/tools/bin/nxlink -a <switch-ip> -s out/switch-deko/black.nro XBE_PERF_STATS=1
```

The game files still need to be on the SD card. `-s` prints the game's log in your terminal. Arguments of the form `NAME=value` set these options:

| Option | Effect |
| --- | --- |
| `XBE_PERF_STATS=1` | Enable periodic frame, GPU, audio and clock reports. Off by default. |
| `BLACK_PERF_DIAG=1` | Enable the same reports plus detailed draw capture statistics |
| `BLACK_PROF=1` | Sampling profiler of the game thread, with function names |
| `BLACK_PROF_TABLE=1` | Also stream cumulative instruction counts for `prof_report.py`. Large dumps interrupt sampling. |
| `BLACK_PROF_SLOW=16.67` | Split sampled frames by game-thread CPU time in milliseconds (default 18) |
| `BLACK_SKIP_FILMS=1` | End every film as it starts, except the menu backgrounds |

For combat profiling, generate a matching symbol table with `python3 switch/tools/prof_sym.py out/switch-deko/black.elf out/switch-deko/black.sym` and place it beside the NRO in `sdmc:/switch/black/`. Use `BLACK_PROF=1 BLACK_PROF_SLOW=16.67 BLACK_PERF_DIAG=1`. Every ten seconds the profiler reports mean CPU time and estimated wall time per function for each group. Estimates include waits. Inclusive times overlap. Frames spanning multiple swaps or lasting 100 ms or more are excluded from these groups. Confirm FPS separately with sampling off.

### Tests

The optional tests in `tests/` use a native development environment with CMake, Ninja and a C++20 compiler. For example, to run the input test locally:

```sh
cmake -S switch/tools -B out/test-tools -G Ninja
g++ -std=c++20 -O2 -Itests/switch_mock -I"$(cat out/test-tools/sdk_dir.txt)/runtime" tests/switch_input_test.cpp switch/headless/switch_input.cpp -o out/switch-input-test && out/switch-input-test
```

## Layout

| Path | Contents |
| --- | --- |
| `config/game.toml` | Recompiler configuration: functions, partitions, hooks |
| `src/game/` | Native replacements for hot functions, and game hooks |
| `src/d3d/` | Direct3D 8 for the inlined XDK code, and the render thread |
| `switch/deko3d/` | The deko3d renderer: NV2A shader translation, shader cache, draw state |
| `switch/headless/` | Switch platform layer: entry, input, audio, clocks, profiler |
| `docker/` | The Docker build environment and `docker/build.sh` |
| `switch/tools/` | Recompiler build, profiler symbols and reports, test helpers |
| `tools/` | Build helpers, among them `mmx2c.py`, which translates the video decoder's IDCTs from your `default.xbe` |
| `tests/` | Host tests |

## Credits

- [TGP482](https://github.com/TGP482): the original BLACK recompilation and Xbox XBE Recomp.
- The [CoD4 Switch port](https://github.com/falk/KisakCOD-nx): deko3d and Horizon platform reference.
- [portingpete/Black-2006-Recomp](https://github.com/portingpete/Black-2006-Recomp): additional reference.
- [deko3d](https://github.com/devkitPro/deko3d), [UAM](https://github.com/devkitPro/uam) and [libnx](https://github.com/switchbrew/libnx).
- BLACK is © Electronic Arts / Criterion Games. This project is not affiliated with or endorsed by them.
