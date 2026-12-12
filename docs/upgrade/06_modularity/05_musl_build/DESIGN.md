# Phase 6, step 5: a static musl build — design

**Status:** built and measured on arm64 (§7). x64 is not built yet, and the
sparse filters are still more than 10% slower: to be decided.

Step 5 of [../ARCHITECTURE.md §5](../ARCHITECTURE.md#5-order-of-work). It is
the first step towards the VSCode extension (§4).

**The goal:** one Linux binary for each CPU, x64 and arm64, that runs on any
distribution, with what it costs in speed measured. The host program itself is
step 6. This step proves that what it is made of builds, passes its tests and
is fast enough: the engine, the platform, the capture service and the wire.

No screen changes, so there is no mockup.

## 1. Summary

### 1.1 Why

| | As-is | To-be |
|---|---|---|
| A Linux binary | Linked to the building machine's glibc: one built on Ubuntu 24.04 does not start on 20.04 | Static against musl: it needs no library from the system |
| Where it is built | On whatever Linux there is. The presets are not verified | In a pinned Alpine container, on any machine with Docker |
| What a headless build takes | All of it, with SDL3 and Dear ImGui | `IV_BUILD_UI=OFF` leaves the window and the views out |
| Compilers the code has met | Apple Clang, Emscripten | GCC as well |
| Speed on Linux | Not measured | Measured, against a glibc build of the same compiler |

### 1.2 Choices

| Choice | Instead of | Reason |
|---|---|---|
| Alpine and its GCC | Cross-compiling with Zig from macOS | musl is Alpine's own libc: nothing to cross-configure, and the tests run where the binary is built |
| Static musl | Building on Ubuntu 20.04 | An old glibc only moves the lowest system that runs it. It also needs a newer compiler than 20.04 has |
| musl's allocator first | Linking mimalloc at once | It is a dependency to be earned by a measurement (§6) |

### 1.3 Philosophy

- A binary needs nothing from the system it runs on.
- The libc is a choice of the build; no code asks which it is.
- A build takes only what its target needs.
- Tests run where the binary is built, and the binary where it is used.
- Measure before adding a dependency.
- No warning is silenced to make a compiler pass.

## 2. High-level design

```mermaid
flowchart TB
    Source["source"]
    subgraph Alpine["Alpine container, x64 or arm64"]
        Build["cmake preset linux-musl-release"]
        Tests["ctest"]
    end
    subgraph Ubuntu2404["Ubuntu 24.04 container"]
        Glibc["the same build, glibc, not static"]
    end
    subgraph Run["Run where it is used"]
        R20["Ubuntu 20.04"]
        R24["Ubuntu 24.04"]
    end
    Bench["iv_bench: musl against glibc"]

    Source --> Build --> Tests
    Build -->|"static binaries"| R20 & R24
    Source --> Glibc
    Build --> Bench
    Glibc --> Bench
```

## 3. Low-level design

There are no new classes. What changes is which targets a build has.

```mermaid
flowchart LR
    subgraph Always["Built always"]
        base & ports & adb & device & platform
        core & api & engine & capture & wire
        bridges["bridge/local, bridge/rpc"]
        host & mvu & table["ui-table"] & app["logcat/app"]
        cli["apps/cli"] & bench
    end
    subgraph UI["Only with IV_BUILD_UI"]
        SDL3 & imgui["Dear ImGui"]
        kit["ui-kit"] & window["ui-window"] & lui["logcat/ui"]
        common["apps/common"] & desktop["apps/desktop"] & gallery["apps/ui-gallery"]
    end
    UI --> Always
```

Nothing built always may link something of the second group. A build with
`IV_BUILD_UI=OFF` is the check of that, which is part of row 14 of the
architecture.

## 4. Pseudo code

### 4.1 CMake

```cmake
option(IV_BUILD_UI "The window, the views and the apps with a window" ON)
if(IV_BUILD_UI)   # in CMakeLists.txt, Dependencies.cmake and tests/
```

```jsonc
{
  "name": "linux-musl-release",
  "inherits": "linux-base",
  "cacheVariables": {
    "CMAKE_BUILD_TYPE": "Release",
    "IV_BUILD_UI": "OFF",
    "IV_BUILD_PYTHON": "OFF",   // a Python module cannot be static
    // musl gives a thread 128 KB of stack unless the binary says more.
    "CMAKE_EXE_LINKER_FLAGS": "-static -Wl,-z,stack-size=8388608"
  }
}
```

### 4.2 Containers

```dockerfile
# docker/linux-musl.Dockerfile
FROM alpine:3.22
RUN apk add --no-cache build-base cmake ninja linux-headers

# docker/linux-glibc.Dockerfile, the baseline
FROM ubuntu:24.04
RUN apt-get update && apt-get install -y g++-14 cmake ninja-build
```

### 4.3 The script

```sh
# scripts/linux_build.sh <musl|glibc> <x64|arm64>
build the image for that platform
run in it, with the source mounted:
    cmake --preset linux-<libc>-release -B build/linux-<libc>-<arch>
    cmake --build ...
    ctest ...
```

The glibc preset is the musl one without `-static`.

## 5. Files to change

| File | What |
|---|---|
| `CMakeLists.txt`, `cmake/Dependencies.cmake`, `tests/CMakeLists.txt` | `IV_BUILD_UI` |
| `CMakePresets.json` | `linux-musl-release`, `linux-glibc-release` |
| `docker/linux-musl.Dockerfile`, `docker/linux-glibc.Dockerfile` | New |
| `scripts/linux_build.sh` | New |
| Sources and tests | What GCC and musl refuse. Not known until it is built |

### 5.1 Order

| Sub-step | What | Done when |
|---|---|---|
| A | `IV_BUILD_UI` | macOS and web build and pass as before; a build with it off passes |
| B | The musl container, preset and script | Every test passes in Alpine, on arm64 and x64 |
| C | Run on Ubuntu, and measure | §6 |

A warning of GCC that cannot be met by changing the code is brought to you
before anything is silenced.

## 6. Verification

| What | How |
|---|---|
| It is static | `file` says "statically linked" for each binary |
| It runs on both Ubuntus | `iv_cli` on the sample log, and the test binaries of the engine, platform and capture, run in `ubuntu:20.04` and `ubuntu:24.04` |
| Nothing else changed | `macos-debug`, `macos-release`, `web-release` |
| Speed | `iv_bench`, musl against glibc, below |

**Measuring.** Both builds run on the same machine, over logs made by
`scripts/log_gen.py`, kept in a Docker volume so that the mount is not what is
timed. Cases: building the cache, loading from it, each filter set, and a
search, each three times, with the middle time taken.

On this Mac the containers are arm64 in a virtual machine: the figures compare
the two libraries, and say nothing of speed in general. x64 under emulation is
for tests only. Figures for x64 need a Linux or WSL machine.

**What the figures decide.** If musl is more than 10% slower in any case,
mimalloc is linked into the static build and it is measured again. If it is
still slower, we decide together. The table goes in a §7 of this document.

**By hand, by you:** on a real Linux machine with a device, `iv_cli devices`
and `iv_cli logcat` from the static binary.

## 7. Results

On 2026-12-11, arm64, in a virtual machine on a Mac (10 CPUs, 4 GB), with GCC
14.2.0 and 6 workers, over 1 GB in 10 files and 8.1 million lines.

**Built and run.** All 694 tests pass in Alpine, and in the glibc build on
Ubuntu 24.04. Every binary is statically linked, and the 15 test binaries and
`iv_cli` of the static build (before mimalloc) run on Ubuntu 20.04 and 24.04.

**What GCC refused**, each met in the code: `{:?}` in a format (bench/proto),
a conditional of a number and an enum (`BlockCodec`), a `std::move` of a const
(`ConcatToTemp`), and, with glibc only, `std::mt19937` giving a 64-bit number
(a test).

**Speed**, in seconds, the middle of three rounds. "x" is against glibc in the
same rounds.

| Case | glibc | musl alone, x | musl with mimalloc | x |
|---|---|---|---|---|
| Building the cache | 1.13 | 1.67 | 1.21 | 1.07 |
| Loading from it | 0.07 | 1.00 | 0.06 | 0.86 |
| Plain filters | 0.51 | 1.09 | 0.57 | 1.12 |
| Mixed filters | 0.85 | 1.16 | 0.95 | 1.12 |
| Sparse filters | 0.39 | 1.31 | 0.56 | 1.44 |
| Search | 0.54 | 1.04 | 0.56 | 1.04 |

mimalloc (3.7.2, `IV_MIMALLOC`) is in the musl preset: it takes the cost of
building the cache from 67% to 7%. Three cases stay above 10%, sparse filters
well above.

The likely cause of the rest, not yet profiled: `LiteralMatcher` scans with
`std::memchr`, which musl writes in C and glibc with vector instructions.

**Not done:** x64, and `iv_cli devices` and `logcat` with a device.

