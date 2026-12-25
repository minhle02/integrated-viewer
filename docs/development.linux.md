# Development on Linux

This guide tells you how to build and test the project for Linux. The general guide is [development.md](development.md). Read it first for the tools, the tests and the code checks.

## What builds for Linux

This section lists the Linux presets and their state.

| Preset | Builds | State |
|---|---|---|
| `linux-musl-release` | The engine side, with no window, linked statically against musl | Used, through `scripts/linux_build.sh` |
| `linux-glibc-release` | The same build, against glibc. The speed of the musl build is compared with this build. | Used, through `scripts/linux_build.sh` |
| `linux-x64-debug`, `linux-x64-release` | Everything, but not the desktop app | Not verified |

The **engine side** is everything except the window: the engine, `iv_logcat_host`, `iv_cli` and the tests. The two container presets set `IV_BUILD_UI` to `OFF`, so they build no SDL and no Dear ImGui.

The musl build is static, so one binary runs on every Linux distribution. The VSCode extension uses this binary for its Linux packages.

## Build in a container

This section tells you how to build the engine side without a Linux machine. You need Docker.

```sh
scripts/linux_build.sh musl arm64      # <musl|glibc> <x64|arm64>
JOBS=8 scripts/linux_build.sh glibc x64
```

The script does these steps:

1. It builds an image from `docker/linux-<libc>.Dockerfile`.
2. It mounts the source tree read-only. It does not write to the source tree.
3. It configures the preset `linux-<libc>-release`, builds it, and runs `ctest`.

The build stays in the Docker volume `iv-linux-<libc>-<arch>`, so the next build is quick. `JOBS` sets how many files compile at the same time. The default is 4, because one compiler can use 1 GB of memory.

| Image | Base | Compiler |
|---|---|---|
| `docker/linux-musl.Dockerfile` | Alpine 3.22 | GCC of Alpine (`build-base`) |
| `docker/linux-glibc.Dockerfile` | Ubuntu 24.04 | GCC 14, the same major version as Alpine's |

To copy `iv_logcat_host` out of the volume:

```sh
docker run --rm -v iv-linux-musl-arm64:/build alpine \
  cat /build/apps/logcat-engine/iv_logcat_host > iv_logcat_host
```

## Notes on the musl build

This section lists the settings that the musl build needs.

- musl gives each thread 128 KB of stack, unless the binary asks for more. So the preset links with `-Wl,-z,stack-size=8388608` (8 MB).
- The preset uses mimalloc (`IV_MIMALLOC=ON`), not the allocator of musl.
- The preset sets `IV_LOG_LEVEL` to 5, and does not build the Python SDK (`IV_BUILD_PYTHON=OFF`).
- On arm64, sparse filters are 1.44 times slower with musl than with glibc. The speed on x64 is not measured.

## Build on a Linux machine

This section tells you how to build directly on Linux. Nobody verified the `linux-x64-*` presets yet.

```sh
cmake --preset linux-x64-release
cmake --build --preset linux-x64-release
ctest --preset linux-x64-release
```

You need CMake 3.28 or later, Ninja and a C++23 compiler. The presets with the window also build SDL3, so the machine probably needs the development packages for its display system. Nobody checked which packages.

## VSCode packages for Linux

This section tells you how to make the `linux-x64` and `linux-arm64` packages of the extension.

```sh
cd apps/vscode
node scripts/package.mjs --target linux-arm64 --engine <path to iv_logcat_host>
```

- Use the musl build of `iv_logcat_host`, from the container.
- Make the Linux packages on Linux or macOS. On Windows, the engine loses its executable mode.
- In VSCode, `.vscode/launch.json` finds the engine at `build/linux-musl-release/apps/logcat-engine/iv_logcat_host` on Linux.

## Not available on Linux

This section lists what the Linux builds do not have yet.

- The desktop app, `iv_integrated_desktop`. It needs the OpenH264 library, and CMake has no binary of it for Linux. So the Linux presets do not build the app.
- `scripts/evict_cache.py` works only on macOS. A load time "from the disk" needs another way to empty the file cache.
- A static Linux wheel of the Python SDK is an open question.
