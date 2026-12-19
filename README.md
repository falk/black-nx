# Build black-nx with Docker

**The only supported way to build black-nx is to run `./docker/build.sh` with Docker.**

## Requirements

- Git, Bash and [Docker](https://docs.docker.com/get-docker/) running Linux containers.
- `default.xbe` extracted from your own copy of the **USA Xbox release of BLACK**. This is the only game file the build needs.
- Internet access and several gigabytes of free space for the first Docker image and build cache. A clean Linux build used about 370 MiB more in the checkout.

On Linux or macOS, open a terminal. On Windows, enable Docker Desktop integration for your WSL2 distribution and run the commands in Bash from your WSL home directory. Check that `docker info` works before starting.

## Building

Replace `/path/to/your/game` with the directory containing the extracted file.

```sh
git clone https://github.com/falk/black-nx.git BLACK-XBERecomp
cd BLACK-XBERecomp
mkdir -p assets
cp "/path/to/your/game/default.xbe" assets/default.xbe
./docker/build.sh
```

The Nintendo Switch build produces **`out/switch-deko/black.nro`**.

The first build takes several minutes. Docker prepares the Switch toolchain, recompiler and shader compiler, then runs the build in a container with networking disabled. It mounts `assets/default.xbe` read-only and keeps it out of the image.

To rebuild after updating the checkout, run `./docker/build.sh` again. The build reuses Docker layers, generated C++ in `out/docker/generated/` and compiled objects in `out/switch-deko/`.

## Build options

| Command | Effect |
|---|---|
| `./docker/build.sh` | Release build with SD logging off. The sampling profiler is available. |
| `PROF=0 ./docker/build.sh` | Leave out the sampling profiler. |
| `DEBUG=1 ./docker/build.sh` | Debug build with SD logging on. |
| `PROFILE=1 ./docker/build.sh` | Profile build with SD logging on. Explicit `PROF=1` also enables logging. |
| `JOBS=2 ./docker/build.sh` | Reduce parallel jobs from four to two if Docker runs out of memory. |
