# Third-party libraries, each pinned to an exact version and archive hash.
include(FetchContent)

# Regular expressions, for filters and search: RE2, and Abseil which it needs.
# Abseil is the long-term release of RE2's time. Newer ones deprecate functions
# that this RE2 calls, which fills the build with warnings.
set(ABSL_PROPAGATE_CXX_STD ON)
set(ABSL_ENABLE_INSTALL OFF)
set(RE2_INSTALL OFF CACHE BOOL "" FORCE)
if(WIN32)
  # Off by default, Abseil sets CMAKE_MSVC_RUNTIME_LIBRARY to the dynamic CRT
  # itself regardless of what the rest of the project asked for, which then
  # conflicts at link time with everything else's choice of runtime.
  set(ABSL_MSVC_STATIC_RUNTIME ON)
endif()
FetchContent_Declare(absl
  URL https://github.com/abseil/abseil-cpp/releases/download/20250814.2/abseil-cpp-20250814.2.tar.gz
  URL_HASH SHA256=f9148fb00ec98a2396bdf875c99a78e6a70afa662b107862d92b285d857a8320
  DOWNLOAD_EXTRACT_TIMESTAMP FALSE
  EXCLUDE_FROM_ALL
  SYSTEM
  OVERRIDE_FIND_PACKAGE)  # so that RE2 finds this one
FetchContent_Declare(re2
  URL https://github.com/google/re2/releases/download/2025-11-05/re2-2025-11-05.tar.gz
  URL_HASH SHA256=87f6029d2f6de8aa023654240a03ada90e876ce9a4676e258dd01ea4c26ffd67
  DOWNLOAD_EXTRACT_TIMESTAMP FALSE
  EXCLUDE_FROM_ALL
  SYSTEM)
FetchContent_MakeAvailable(absl re2)

# Compression of the log cache: zstd, as a static library and nothing else.
# Each block is worked on by one thread, so zstd's own threads are left out.
set(ZSTD_BUILD_PROGRAMS OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_CONTRIB OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_SHARED OFF CACHE BOOL "" FORCE)
set(ZSTD_BUILD_STATIC ON CACHE BOOL "" FORCE)
set(ZSTD_MULTITHREAD_SUPPORT OFF CACHE BOOL "" FORCE)
set(ZSTD_LEGACY_SUPPORT OFF CACHE BOOL "" FORCE)
FetchContent_Declare(zstd
  URL https://github.com/facebook/zstd/releases/download/v1.5.7/zstd-1.5.7.tar.gz
  URL_HASH SHA256=eb33e51f49a15e023950cd7825ca74a4a2b43db8354825ac24fc1b7ee09e6fa3
  DOWNLOAD_EXTRACT_TIMESTAMP FALSE
  SOURCE_SUBDIR build/cmake
  EXCLUDE_FROM_ALL
  SYSTEM)
FetchContent_MakeAvailable(zstd)

# The allocator of a build that asks for it: only its object file.
if(IV_MIMALLOC)
  set(MI_BUILD_SHARED OFF)
  set(MI_BUILD_STATIC OFF)
  set(MI_BUILD_OBJECT ON)
  set(MI_BUILD_TESTS OFF)
  # On by default on arm64, which then needs a CPU of ARMv8.1: not every one is.
  set(MI_NO_OPT_ARCH ON)
  FetchContent_Declare(mimalloc
    URL https://github.com/microsoft/mimalloc/archive/refs/tags/v3.7.2.tar.gz
    URL_HASH SHA256=17dc88504eeb6afd06608fb3ee9ded73e1b482a8a606fbccf195a0fd3200b7eb
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    EXCLUDE_FROM_ALL
    SYSTEM)
  FetchContent_MakeAvailable(mimalloc)
endif()

# The window and its input, for the desktop apps: SDL3, with only the parts of
# it that a window needs.
if(IV_BUILD_UI)
  set(SDL_SHARED OFF)
  set(SDL_STATIC ON)
  set(SDL_TEST_LIBRARY OFF)
  set(SDL_AUDIO OFF)
  set(SDL_CAMERA OFF)
  set(SDL_HAPTIC OFF)
  set(SDL_SENSOR OFF)
  if(EMSCRIPTEN)
    # Off by default there, and without it SDL's locks do nothing.
    set(SDL_PTHREADS ON)
  endif()
  FetchContent_Declare(SDL3
    URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
    URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    EXCLUDE_FROM_ALL
    SYSTEM)
  FetchContent_Declare(imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.93.1.tar.gz
    URL_HASH SHA256=ab054563b427b32d3096a1bd975813d355aaabecfeb537f13cfda9d1dedfe2af
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    SYSTEM)
  FetchContent_MakeAvailable(SDL3 imgui)

  # Dear ImGui has no build files of its own.
  add_library(iv_imgui STATIC EXCLUDE_FROM_ALL
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_sdlrenderer3.cpp
    ${imgui_SOURCE_DIR}/misc/cpp/imgui_stdlib.cpp)
  target_include_directories(iv_imgui SYSTEM PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
    ${imgui_SOURCE_DIR}/misc/cpp)
  target_compile_definitions(iv_imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
  target_link_libraries(iv_imgui PUBLIC SDL3::SDL3)
endif()

# The messages between an app and an engine at the other end of a connection:
# FlatBuffers. Its library is headers only. Its compiler, flatc, makes the code
# of the schema, so it runs on the machine that builds: in a cross build, such
# as for the browser, it is built apart with that machine's own compiler.
FetchContent_Declare(flatbuffers
  URL https://github.com/google/flatbuffers/archive/refs/tags/v25.12.19.tar.gz
  URL_HASH SHA256=f81c3162b1046fe8b84b9a0dbdd383e24fdbcf88583b9cb6028f90d04d90696a
  DOWNLOAD_EXTRACT_TIMESTAMP FALSE
  SOURCE_SUBDIR iv-none  # fetched only: what is built of it is chosen below
  SYSTEM)
FetchContent_MakeAvailable(flatbuffers)
add_library(iv_flatbuffers INTERFACE)
target_include_directories(iv_flatbuffers SYSTEM INTERFACE
  ${flatbuffers_SOURCE_DIR}/include)
set(IV_FLATC_OPTIONS
  -DFLATBUFFERS_BUILD_TESTS=OFF
  -DFLATBUFFERS_BUILD_FLATLIB=OFF
  -DFLATBUFFERS_BUILD_FLATC=ON
  -DFLATBUFFERS_INSTALL=OFF
  -DFLATBUFFERS_LIBCXX_WITH_CLANG=OFF)
if(CMAKE_CROSSCOMPILING)
  include(ExternalProject)
  set(IV_FLATC_DIR ${CMAKE_BINARY_DIR}/flatc-host)
  set(IV_FLATC ${IV_FLATC_DIR}/flatc${CMAKE_HOST_EXECUTABLE_SUFFIX})
  # No toolchain file is passed on, so the machine's own compiler is used.
  ExternalProject_Add(iv_flatc_host
    SOURCE_DIR ${flatbuffers_SOURCE_DIR}
    BINARY_DIR ${IV_FLATC_DIR}
    CMAKE_ARGS ${IV_FLATC_OPTIONS} -DCMAKE_BUILD_TYPE=Release
    BUILD_COMMAND ${CMAKE_COMMAND} --build <BINARY_DIR> --target flatc
    INSTALL_COMMAND ""
    BUILD_BYPRODUCTS ${IV_FLATC}
    EXCLUDE_FROM_ALL TRUE)
  set(IV_FLATC_TARGET iv_flatc_host)
else()
  foreach(option IN LISTS IV_FLATC_OPTIONS)
    string(REGEX MATCH "^-D([^=]+)=(.*)$" ignored ${option})
    set(${CMAKE_MATCH_1} ${CMAKE_MATCH_2} CACHE BOOL "" FORCE)
  endforeach()
  add_subdirectory(${flatbuffers_SOURCE_DIR} ${flatbuffers_BINARY_DIR}
    EXCLUDE_FROM_ALL SYSTEM)
  set(IV_FLATC $<TARGET_FILE:flatc>)
  set(IV_FLATC_TARGET flatc)
endif()

# The text of the settings: toml++, which is headers only. Only one source,
# TomlCodec.cpp, includes it. Without exceptions, so that a parse gives a
# result in place of a throw. Windows compatibility is off: it needs wide text
# that nothing here uses.
FetchContent_Declare(tomlplusplus
  URL https://github.com/marzer/tomlplusplus/archive/refs/tags/v3.4.0.tar.gz
  URL_HASH SHA256=8517f65938a4faae9ccf8ebb36631a38c1cadfb5efa85d9a72e15b9e97d25155
  DOWNLOAD_EXTRACT_TIMESTAMP FALSE
  SOURCE_SUBDIR iv-none  # fetched only: it is used as headers
  EXCLUDE_FROM_ALL
  SYSTEM)
FetchContent_MakeAvailable(tomlplusplus)
add_library(iv_tomlplusplus INTERFACE)
target_include_directories(iv_tomlplusplus SYSTEM INTERFACE
  ${tomlplusplus_SOURCE_DIR}/include)
target_compile_definitions(iv_tomlplusplus INTERFACE
  TOML_EXCEPTIONS=0
  TOML_HEADER_ONLY=1
  TOML_ENABLE_WINDOWS_COMPAT=0)

# The language of the plugins: Lua 5.4, built from its source as C. Only the
# core and the libraries that plugins may use are built: not the ones for files,
# the operating system, loading of libraries, debugging and coroutines, so that
# they cannot be opened by mistake. Its warnings are off: it is not our code.
if(IV_BUILD_UI)
  FetchContent_Declare(lua
    URL https://www.lua.org/ftp/lua-5.4.9.tar.gz
    URL_HASH SHA256=2335b6c582a52654f94612bf10d2f4672805d05329aa6568b1d8cd9e5c6fb8e6
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    SOURCE_SUBDIR iv-none  # fetched only: Lua has no CMake file
    EXCLUDE_FROM_ALL
    SYSTEM)
  FetchContent_MakeAvailable(lua)
  set(IV_LUA_SOURCES
    lapi lauxlib lbaselib lcode lctype ldebug ldo ldump lfunc lgc llex lmathlib
    lmem lobject lopcodes lparser lstate lstring lstrlib ltable ltablib ltm
    lundump lutf8lib lvm lzio)
  list(TRANSFORM IV_LUA_SOURCES PREPEND ${lua_SOURCE_DIR}/src/)
  list(TRANSFORM IV_LUA_SOURCES APPEND .c)
  add_library(iv_lua STATIC ${IV_LUA_SOURCES})
  set_target_properties(iv_lua PROPERTIES C_STANDARD 99 C_EXTENSIONS OFF)
  target_include_directories(iv_lua SYSTEM PUBLIC ${lua_SOURCE_DIR}/src)
  if(MSVC)
    target_compile_options(iv_lua PRIVATE /w)
  else()
    target_compile_options(iv_lua PRIVATE -w)
  endif()
endif()

# The packs of the plugins (.ivplugin) are zip files: miniz 3.1.0, its one
# source file of the release, built as C. Its zlib names are off, so that they
# meet no other library's, and so is its stdio: the app reads the pack itself,
# so that a path on Windows is not cut to its code page. Its warnings are off:
# it is not our code.
if(IV_BUILD_UI)
  FetchContent_Declare(miniz
    URL https://github.com/richgel999/miniz/releases/download/3.1.0/miniz-3.1.0.zip
    URL_HASH SHA256=f9d3e769ec5fd5583955a3c22eea457fe806be0d507805966d1a5b0410c77dda
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    SOURCE_SUBDIR iv-none  # fetched only: its CMake file is for the sources
    EXCLUDE_FROM_ALL
    SYSTEM)
  FetchContent_MakeAvailable(miniz)
  add_library(iv_miniz STATIC ${miniz_SOURCE_DIR}/miniz.c)
  set_target_properties(iv_miniz PROPERTIES C_STANDARD 99 C_EXTENSIONS OFF)
  target_include_directories(iv_miniz SYSTEM PUBLIC ${miniz_SOURCE_DIR})
  target_compile_definitions(iv_miniz PUBLIC MINIZ_NO_ZLIB_COMPATIBLE_NAMES
    MINIZ_NO_STDIO)
  if(MSVC)
    target_compile_options(iv_miniz PRIVATE /w)
  else()
    target_compile_options(iv_miniz PRIVATE -w)
  endif()
endif()

# The terminal emulator of the terminal app: libvterm 0.3.3, built from its
# source as C. The archive has the generated tables already, so the build needs
# no Perl. Its warnings are off: it is not our code.
if(IV_BUILD_UI)
  FetchContent_Declare(libvterm
    URL https://www.leonerd.org.uk/code/libvterm/libvterm-0.3.3.tar.gz
    URL_HASH SHA256=09156f43dd2128bd347cbeebe50d9a571d32c64e0cf18d211197946aff7226e0
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    SOURCE_SUBDIR iv-none  # fetched only: libvterm has no CMake file
    EXCLUDE_FROM_ALL
    SYSTEM)
  FetchContent_MakeAvailable(libvterm)
  file(GLOB IV_LIBVTERM_SOURCES CONFIGURE_DEPENDS ${libvterm_SOURCE_DIR}/src/*.c)
  add_library(iv_libvterm STATIC ${IV_LIBVTERM_SOURCES})
  set_target_properties(iv_libvterm PROPERTIES C_STANDARD 99 C_EXTENSIONS OFF)
  target_include_directories(iv_libvterm SYSTEM PUBLIC ${libvterm_SOURCE_DIR}/include)
  target_include_directories(iv_libvterm PRIVATE ${libvterm_SOURCE_DIR}/src)
  if(MSVC)
    target_compile_options(iv_libvterm PRIVATE /w)
  else()
    target_compile_options(iv_libvterm PRIVATE -w)
  endif()
endif()

# The decoder of the .xz files that the web pages fetch in place of their apps'
# .wasm and .data: XZ Embedded. Browsers cannot unpack xz themselves.
# apps/web-common builds it into a small module of its own.
if(EMSCRIPTEN AND IV_BUILD_UI)
  FetchContent_Declare(xz_embedded
    URL https://github.com/tukaani-project/xz-embedded/archive/refs/tags/v2024-12-30.tar.gz
    URL_HASH SHA256=ee12fa8c49c9c0ef4a144af4234d2530d786c1ce14247a7d5fc92a946628977d
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    SOURCE_SUBDIR iv-none  # fetched only: XZ Embedded has no CMake file
    EXCLUDE_FROM_ALL
    SYSTEM)
  FetchContent_MakeAvailable(xz_embedded)
endif()

# The Python SDK, for a host's server: Python only, with the program iv_logcat_host.
# The interpreter is for its tests. Not in a cross build: the program there is
# not one this machine runs.
if(NOT CMAKE_CROSSCOMPILING)
  find_package(Python 3.9 COMPONENTS Interpreter)
endif()
include(CMakeDependentOption)
cmake_dependent_option(IV_BUILD_PYTHON "Build the Python SDK, ivlogcat" ON
  "Python_FOUND;NOT CMAKE_CROSSCOMPILING" OFF)

if(BUILD_TESTING)
  FetchContent_Declare(Catch2
    URL https://github.com/catchorg/Catch2/archive/refs/tags/v3.16.1.tar.gz
    URL_HASH SHA256=d16bd1b8b2364918bd472cb216394acb93bde6784890df0d91bccfb3f28d777d
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    SYSTEM)
  FetchContent_MakeAvailable(Catch2)

  list(APPEND CMAKE_MODULE_PATH "${catch2_SOURCE_DIR}/extras")
endif()
