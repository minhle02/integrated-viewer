cmake_minimum_required(VERSION 3.28)

project(IntegratedViewer VERSION 0.1.0 LANGUAGES CXX C)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(WIN32)
  # Static, so the desktop apps need nothing from the machine beyond what
  # Windows itself ships: they are a plain, unsigned zip, with no installer
  # to carry a Visual C++ Redistributable in. (cmake/ClangXwin.cmake sets the
  # equivalent for its own cross-compiler driver separately.)
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

option(IV_WARNINGS_AS_ERRORS "Treat warnings in project code as errors" ON)
# Without it a build has no SDL and no Dear ImGui: the engine, what it is served
# with, and the command-line tools.
option(IV_BUILD_UI "Build the window, the views and the apps with a window" ON)
# For a static musl build: musl's allocator is slow with many threads.
option(IV_MIMALLOC "Allocate with mimalloc, not with the libc's allocator" OFF)
# The most chatty log call that is compiled in, as a number of iv/base/Log.h
# (1 fatal ... 6 verbose). Empty: that header's own, warning in a release build.
# The engine program builds it in to debug, so that --log-level has what to send.
set(IV_LOG_LEVEL "" CACHE STRING "Most chatty log level compiled in, 1 to 6")
set(IV_SANITIZER "" CACHE STRING "Sanitizers to enable, such as 'address,undefined' or 'thread'")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# Applied before dependencies are added, so they are instrumented too.
include(Sanitizers)
include(Web)
include(Warnings)
include(Module)
include(WindowsGuiApp)

if(IV_LOG_LEVEL)
  add_compile_definitions(IV_LOG_LEVEL=${IV_LOG_LEVEL})
endif()

include(CTest)  # defines BUILD_TESTING
include(Dependencies)
include(OpenH264)
include(ScrcpyServer)

add_subdirectory(modules/base)
if(IV_MIMALLOC)
  # Every program links base, so every program gets the allocator. As one
  # object, whose malloc the linker takes before the libc's.
  target_link_libraries(iv_base PUBLIC $<TARGET_OBJECTS:mimalloc-obj>)
endif()
# The app, and how it reaches an engine at the other end of a connection. This
# is all that a webview build has.
add_subdirectory(modules/ports)
add_subdirectory(modules/kvstorage)
add_subdirectory(modules/options)
add_subdirectory(modules/mvu)
add_subdirectory(modules/config/app)
add_subdirectory(modules/logcat/core)
add_subdirectory(modules/plugin/core)
add_subdirectory(modules/scrcpy/core)
add_subdirectory(modules/scrcpy/api)
add_subdirectory(modules/scrcpy/app)
add_subdirectory(modules/logcat/api)
add_subdirectory(modules/logcat/wire)
add_subdirectory(modules/bridge/rpc)
add_subdirectory(modules/bridge/switch)
add_subdirectory(modules/table-model)
add_subdirectory(modules/logcat/app)
add_subdirectory(modules/logcat/client)

if(EMSCRIPTEN AND NOT IV_WEB_THREADS)
  if(IV_BUILD_UI)
    message(FATAL_ERROR "The web app needs IV_WEB_THREADS: set IV_BUILD_UI off")
  endif()
  add_subdirectory(apps/logcat-webview)
else()
  # The loop that waits for devices, sockets and timers.
  add_subdirectory(modules/io)
  add_subdirectory(modules/adb)
  add_subdirectory(modules/device)
  add_subdirectory(modules/platform)
  add_subdirectory(modules/logcat/engine)
  add_subdirectory(modules/logcat/capture)
  add_subdirectory(modules/scrcpy/mirror)
  add_subdirectory(modules/adb-device-jobs)
  add_subdirectory(modules/plugin/helper)
  add_subdirectory(modules/bridge/local)
  if(IV_BUILD_UI)
    add_subdirectory(modules/ui-kit)
    add_subdirectory(modules/ui-window)
    add_subdirectory(modules/config/ui)
    add_subdirectory(modules/logcat/ui)
    add_subdirectory(modules/terminal/core)
    add_subdirectory(modules/terminal/api)
    add_subdirectory(modules/terminal/session)
    add_subdirectory(modules/terminal/app)
    add_subdirectory(modules/terminal/ui)
    add_subdirectory(modules/plugin/lua)
    add_subdirectory(modules/plugin/host)
    add_subdirectory(modules/plugin/ui)
    add_subdirectory(modules/scrcpy/ui)
    add_subdirectory(modules/menu-bar/app)
    add_subdirectory(modules/menu-bar/ui)
    add_subdirectory(modules/settings-page/app)
    add_subdirectory(modules/settings-page/ui)
    add_subdirectory(modules/integrated/app)
    add_subdirectory(modules/integrated/ui)
    include(BundledPlugins)
    iv_find_bundled_plugins()
    add_subdirectory(apps/common)
    add_subdirectory(apps/window-common)
    add_subdirectory(apps/integrated-common)
  endif()
  if(EMSCRIPTEN)
    if(IV_BUILD_UI)
      add_subdirectory(apps/web-common)
      add_subdirectory(apps/logcat-web)
      add_subdirectory(apps/integrated-web)
    endif()
  else()
    add_subdirectory(modules/host)
    add_subdirectory(apps/cli)
    add_subdirectory(apps/logcat-engine)
    if(IV_BUILD_UI)
      add_subdirectory(apps/ui-gallery)
      add_subdirectory(apps/desktop-common)
      # The desktop apps are for Windows and macOS.
      if(APPLE OR WIN32)
        add_subdirectory(apps/logcat-desktop)
      endif()
      if(TARGET iv_openh264)
        add_subdirectory(apps/integrated-desktop)
      endif()
    endif()
    add_subdirectory(bench)
    if(IV_BUILD_PYTHON)
      add_subdirectory(sdk/python)
    endif()
  endif()
endif()

if(BUILD_TESTING)
  add_subdirectory(tests)
endif()

include(Lint)
