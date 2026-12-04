# Builds for Windows with Clang's GNU-style driver against the real MSVC
# headers and libraries, fetched by `xwin` (github.com/Jake-Shadle/xwin),
# instead of a Visual Studio install. This is not how the project is normally
# built for Windows: windows-debug and windows-release build with MSVC, on a
# real Windows machine. This toolchain is for two other cases instead:
#
# - Cross-compiling for Windows from Linux or macOS, to check a Windows build
#   without one, such as in CI on a Linux runner, or a quick check while away
#   from Windows.
# - Running directly on Windows, with a plain LLVM install (which ships its
#   own clang, clang++ and lld-link) in place of the much larger Visual
#   Studio Build Tools. Nothing here has actually been run on Windows, since
#   writing it was itself done from Linux: treat that path as a starting
#   point to fix from, not as verified.
#
# clang-cl, the MSVC-alike driver, would seem the natural choice instead, but
# on at least one tested CMake version it ignores every way of pointing it at
# a working lld-link and always shells out to the one beside the compiler,
# which may be missing shared libraries this system does not have, such as
# ICU's. The plain clang++ driver takes -fuse-ld and -B as given, so this uses
# that, with flags that put it in MSVC-compatible mode by hand.
#
# The Windows CRT and SDK headers and libraries are fetched automatically on
# first use, into IV_XWIN_CACHE_DIR (default: a .cache/xwin folder beside this
# file, untracked and reused across build directories, since fetching them
# takes real time and needs Microsoft's license accepted). xwin itself, the
# Rust program that does the fetching, is installed with cargo if not already
# on PATH. Pass IV_XWIN_SDK to use an SDK already splatted somewhere else
# instead, and IV_XWIN_LINKER for a path or name for a linker that can write
# PE/COFF (lld-link, found most places LLVM is installed) other than the one
# this file finds on its own.
#
# cmake --preset windows-xwin
# cmake --build --preset windows-xwin

set(IV_XWIN_VERSION 0.10.0)
if(NOT DEFINED IV_XWIN_CACHE_DIR)
  get_filename_component(IV_XWIN_CACHE_DIR "${CMAKE_CURRENT_LIST_DIR}/../.cache/xwin" ABSOLUTE)
endif()
if(NOT DEFINED IV_XWIN_SDK)
  set(IV_XWIN_SDK "${IV_XWIN_CACHE_DIR}/sdk")
endif()

# cargo's own install location: ~/.cargo/bin on Linux and macOS, and (since
# rustup sets HOME there too, but a shell that bypasses rustup's env setup
# might not have it) %USERPROFILE%\.cargo\bin on Windows.
set(IV_XWIN_CARGO_BIN_HINTS "$ENV{HOME}/.cargo/bin" "$ENV{USERPROFILE}/.cargo/bin")

if(NOT EXISTS "${IV_XWIN_SDK}/crt/include")
  find_program(IV_XWIN_EXE xwin HINTS ${IV_XWIN_CARGO_BIN_HINTS})
  if(NOT IV_XWIN_EXE)
    find_program(IV_XWIN_CARGO cargo HINTS ${IV_XWIN_CARGO_BIN_HINTS})
    if(NOT IV_XWIN_CARGO)
      message(FATAL_ERROR
        "Need xwin to fetch the Windows CRT and SDK, and found neither xwin "
        "nor cargo to install it with. Install Rust (https://rustup.rs), or "
        "put a built xwin on PATH, then reconfigure.")
    endif()
    message(STATUS "Installing xwin ${IV_XWIN_VERSION} with cargo (only happens once)")
    execute_process(
      COMMAND "${IV_XWIN_CARGO}" install xwin --version "${IV_XWIN_VERSION}"
      RESULT_VARIABLE IV_XWIN_INSTALL_RESULT)
    if(NOT IV_XWIN_INSTALL_RESULT EQUAL 0)
      message(FATAL_ERROR "cargo install xwin failed.")
    endif()
    find_program(IV_XWIN_EXE xwin HINTS ${IV_XWIN_CARGO_BIN_HINTS} REQUIRED)
  endif()

  # Needs network access, and Microsoft's license accepted. cache-dir must
  # share a filesystem with output: xwin moves files between them, and a
  # cross-device move fails.
  message(STATUS "Fetching the Windows CRT and SDK into ${IV_XWIN_SDK} (only happens once)")
  execute_process(
    COMMAND "${IV_XWIN_EXE}" --accept-license
            --cache-dir "${IV_XWIN_CACHE_DIR}/download"
            splat --output "${IV_XWIN_SDK}"
    RESULT_VARIABLE IV_XWIN_SPLAT_RESULT)
  if(NOT IV_XWIN_SPLAT_RESULT EQUAL 0)
    message(FATAL_ERROR "xwin splat failed.")
  endif()
endif()

if(NOT DEFINED IV_XWIN_LINKER)
  if(CMAKE_HOST_WIN32)
    # No separate "system package" to prefer here, unlike Linux below: the
    # LLVM Windows installer's own lld-link is the one to use, and its
    # install adds itself to PATH, so a plain search finds it.
    find_program(IV_XWIN_LINKER NAMES lld-link REQUIRED)
  else()
    # /usr/bin ahead of wherever clang++ itself was found: a Linux distro's
    # own lld-link package is plain, where one bundled with a separate LLVM
    # download may need shared libraries, such as ICU's, this system does
    # not have.
    find_program(IV_XWIN_LINKER NAMES lld-link PATHS /usr/bin /usr/local/bin
      NO_CMAKE_FIND_ROOT_PATH NO_SYSTEM_ENVIRONMENT_PATH REQUIRED)
  endif()
endif()

# Setting these always marks the build as cross-compiling in CMake's eyes,
# even when CMAKE_HOST_WIN32 is already true and nothing is actually being
# cross-compiled: this disables checks that need to run a just-built binary
# (try_run), which here could really be run. Unconfirmed whether anything in
# this project's own build or its fetched dependencies needs one of those.
set(CMAKE_SYSTEM_NAME Windows)
set(CMAKE_SYSTEM_PROCESSOR AMD64)

find_program(IV_XWIN_CLANG clang REQUIRED)
find_program(IV_XWIN_CLANGXX clang++ REQUIRED)
set(CMAKE_C_COMPILER "${IV_XWIN_CLANG}")
set(CMAKE_CXX_COMPILER "${IV_XWIN_CLANGXX}")
set(CMAKE_C_COMPILER_TARGET x86_64-pc-windows-msvc)
set(CMAKE_CXX_COMPILER_TARGET x86_64-pc-windows-msvc)

# A directory on the tool search path (clang's -B) holding only a symlink or
# copy named lld-link, so -fuse-ld=lld picks the one found here first.
set(IV_XWIN_TOOLBIN "${CMAKE_BINARY_DIR}/xwin-toolbin")
if(CMAKE_HOST_WIN32)
  # Needs the real extension to be runnable at all on Windows, unlike on
  # Linux or macOS: CMAKE_EXECUTABLE_SUFFIX is not yet set this early, since
  # it comes from target platform detection, which runs after this file.
  set(IV_XWIN_LLD_LINK_NAME "lld-link.exe")
else()
  set(IV_XWIN_LLD_LINK_NAME "lld-link")
endif()
file(MAKE_DIRECTORY "${IV_XWIN_TOOLBIN}")
if(NOT EXISTS "${IV_XWIN_TOOLBIN}/${IV_XWIN_LLD_LINK_NAME}")
  # COPY_ON_ERROR: a symlink needs an administrator or Developer Mode on
  # Windows, where a plain copy needs neither.
  file(CREATE_LINK "${IV_XWIN_LINKER}" "${IV_XWIN_TOOLBIN}/${IV_XWIN_LLD_LINK_NAME}"
    SYMBOLIC COPY_ON_ERROR)
endif()

execute_process(COMMAND "${IV_XWIN_CLANGXX}" -print-resource-dir
  OUTPUT_VARIABLE IV_XWIN_RESOURCE_DIR OUTPUT_STRIP_TRAILING_WHITESPACE)

set(IV_XWIN_FLAGS
  "-B${IV_XWIN_TOOLBIN}" -fuse-ld=lld -fms-compatibility
  # CodeView debug info, gathered into a PDB by the link flag below: lets a
  # crash address from a machine with no debugger be looked up against the
  # matching .pdb, without it costing anything in the .exe itself.
  -g -gcodeview
  # Static, matching CMAKE_MSVC_RUNTIME_LIBRARY in the root CMakeLists.txt for
  # a real MSVC or clang-cl build: the executable then needs nothing from the
  # machine beyond what Windows itself ships, with no installer to carry a
  # Visual C++ Redistributable in.
  -fms-runtime-lib=static
  # Ahead of the SDK's own copies: clang's resource-dir intrinsic headers
  # (emmintrin.h and the like) are real definitions, where MSVC's are just
  # declarations the compiler is expected to recognize by name, which Clang
  # does not always do, leaving them undefined at link time.
  -isystem "${IV_XWIN_RESOURCE_DIR}/include"
  -isystem "${IV_XWIN_SDK}/crt/include"
  -isystem "${IV_XWIN_SDK}/sdk/include/ucrt"
  -isystem "${IV_XWIN_SDK}/sdk/include/um"
  -isystem "${IV_XWIN_SDK}/sdk/include/shared")
string(JOIN " " IV_XWIN_FLAGS_STR ${IV_XWIN_FLAGS})
set(CMAKE_C_FLAGS_INIT "${IV_XWIN_FLAGS_STR}")
set(CMAKE_CXX_FLAGS_INIT "${IV_XWIN_FLAGS_STR}")

set(IV_XWIN_LIBPATH
  "-L${IV_XWIN_SDK}/crt/lib/x86_64"
  "-L${IV_XWIN_SDK}/sdk/lib/ucrt/x86_64"
  "-L${IV_XWIN_SDK}/sdk/lib/um/x86_64")
string(JOIN " " IV_XWIN_LIBPATH_STR ${IV_XWIN_LIBPATH} "-Wl,/DEBUG")
set(CMAKE_EXE_LINKER_FLAGS_INIT "${IV_XWIN_LIBPATH_STR}")
set(CMAKE_SHARED_LINKER_FLAGS_INIT "${IV_XWIN_LIBPATH_STR}")
set(CMAKE_MODULE_LINKER_FLAGS_INIT "${IV_XWIN_LIBPATH_STR}")

# So CMake's compiler checks, which run before the above is applied to a
# try_compile project in the usual way, still find a working linker.
set(CMAKE_TRY_COMPILE_PLATFORM_VARIABLES IV_XWIN_SDK IV_XWIN_TOOLBIN)
# CMake's internal checks try_compile as Debug by default, which wants a debug
# CRT (msvcrtd.lib) that xwin does not splat unless asked to. This project
# only ever builds Release for Windows this way, so Release is also what the
# checks should use.
set(CMAKE_TRY_COMPILE_CONFIGURATION Release)

set(CMAKE_FIND_ROOT_PATH_MODE_PROGRAM NEVER)
set(CMAKE_FIND_ROOT_PATH_MODE_LIBRARY ONLY)
set(CMAKE_FIND_ROOT_PATH_MODE_INCLUDE ONLY)
