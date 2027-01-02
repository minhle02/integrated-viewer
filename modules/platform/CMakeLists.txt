iv_add_module(iv_platform
  SOURCES
    src/AdbLocator.cpp
    src/ConcatToTemp.cpp
    src/DiskTempFileStore.cpp
    src/EdgeIdentity.cpp
    src/ProgramLoop.cpp
    src/RoutedFileSystem.cpp
    src/StdFileSystem.cpp
    src/TempFileName.cpp
    src/ThreadPool.cpp
    src/TunnelFrames.cpp
    src/TunnelReactor.cpp
  DEPS iv_adb iv_io iv_ports)
# The code of the messages of a helper, of a remote ADB source or of a mirror
# source. iv_tunnel_schema gives it to the modules that read or write them.
set(IV_TUNNEL_GENERATED ${CMAKE_CURRENT_BINARY_DIR}/generated)
set(IV_TUNNEL_SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/schema/tunnel.fbs)
add_custom_command(
  OUTPUT ${IV_TUNNEL_GENERATED}/tunnel_generated.h
  COMMAND ${IV_FLATC} --cpp --scoped-enums --gen-mutable -o ${IV_TUNNEL_GENERATED}
    ${IV_TUNNEL_SCHEMA}
  DEPENDS ${IV_TUNNEL_SCHEMA} ${IV_FLATC_TARGET}
  COMMENT "Making the code of the tunnel schema"
  VERBATIM)
add_custom_target(iv_tunnel_schema_code
  DEPENDS ${IV_TUNNEL_GENERATED}/tunnel_generated.h)
add_library(iv_tunnel_schema INTERFACE)
add_dependencies(iv_tunnel_schema iv_tunnel_schema_code)
# Not ours to warn about.
target_include_directories(iv_tunnel_schema SYSTEM INTERFACE
  ${IV_TUNNEL_GENERATED})
target_link_libraries(iv_tunnel_schema INTERFACE iv_flatbuffers)
target_link_libraries(iv_platform PRIVATE iv_tunnel_schema)
# Its private headers, for the sources in its folders.
target_include_directories(iv_platform PRIVATE src)
if(UNIX)
  target_sources(iv_platform PRIVATE src/MappedFilePosix.cpp)
endif()
# The decoder of the scrcpy viewer's pictures. A browser decodes by itself.
if(NOT EMSCRIPTEN)
  target_sources(iv_platform PRIVATE src/PictureSlot.cpp)
  if(TARGET iv_openh264)
    target_sources(iv_platform PRIVATE src/OpenH264Sink.cpp)
    target_link_libraries(iv_platform PRIVATE iv_openh264)
    if(WIN32)
      target_sources(iv_platform PRIVATE src/OpenH264LibraryWindows.cpp)
    else()
      target_sources(iv_platform PRIVATE src/OpenH264LibraryPosix.cpp)
    endif()
  endif()
endif()
# The browser keeps its caches in its private file system instead.
if(NOT EMSCRIPTEN)
  target_sources(iv_platform PRIVATE src/DiskCacheStore.cpp
    src/DiskFolderStore.cpp
    src/DiskFolders.cpp
    src/DiskKvBackend.cpp
    src/FileConcat.cpp
    src/ProcessServerLauncher.cpp)
endif()
# A browser has no sockets and runs no programs.
if(UNIX AND NOT EMSCRIPTEN)
  target_sources(iv_platform PRIVATE
    src/CommandLinePosix.cpp
    src/ExecutablePathPosix.cpp
    src/PollReactor.cpp
    src/PollProcessesPosix.cpp
    src/PollSocketsPosix.cpp
    src/ProgramLoopDesktop.cpp
    src/ProcessStarterPosix.cpp
    src/StdioPipesPosix.cpp)
endif()
if(WIN32)
  target_sources(iv_platform PRIVATE
    src/CommandLineWindows.cpp
    src/MappedFileWindows.cpp
    src/ExecutablePathWindows.cpp
    src/PollReactor.cpp
    src/PollProcessesWindows.cpp
    src/PollSocketsWindows.cpp
    src/ProgramLoopDesktop.cpp
    src/ProcessStarterWindows.cpp
    src/StdioPipesWindows.cpp)
  # shell32: CommandLineToArgvW.
  target_link_libraries(iv_platform PRIVATE shell32 ws2_32)
endif()
# The bridges to what a browser offers: the files picked in it, the devices of
# the page, and its private file system.
if(EMSCRIPTEN)
  target_sources(iv_platform PRIVATE
    src/web/BrowserAsset.cpp
    src/web/BrowserCall.cpp
    src/web/BrowserDownload.cpp
    src/web/BrowserFilePicker.cpp
    src/web/BrowserFileSystem.cpp
    src/web/BrowserKvBackend.cpp
    src/web/BrowserLoop.cpp
    src/web/BrowserNav.cpp
    src/web/BrowserOverlay.cpp
    src/web/BrowserReactor.cpp
    src/web/BrowserText.cpp
    src/web/BrowserVideo.cpp
    src/web/BrowserWorker.cpp
    src/web/BrowserWindow.cpp
    src/web/OpfsCacheStore.cpp
    src/web/OpfsFolderStore.cpp
    src/web/OpfsTempFileStore.cpp
    src/web/PageTitle.cpp
    src/web/PickedFiles.cpp
    src/web/ProgramLoopBrowser.cpp)
  iv_add_js_library(iv_platform src/web/BrowserAdb.js)
  iv_add_js_library(iv_platform src/web/BrowserAsset.js)
  iv_add_js_library(iv_platform src/web/BrowserCall.js)
  iv_add_js_library(iv_platform src/web/BrowserDownload.js)
  iv_add_js_library(iv_platform src/web/BrowserFiles.js)
  iv_add_js_library(iv_platform src/web/BrowserKv.js)
  iv_add_js_library(iv_platform src/web/BrowserNav.js)
  iv_add_js_library(iv_platform src/web/BrowserOpfs.js)
  iv_add_js_library(iv_platform src/web/BrowserOverlay.js)
  iv_add_js_library(iv_platform src/web/BrowserReactor.js)
  iv_add_js_library(iv_platform src/web/BrowserText.js)
  iv_add_js_library(iv_platform src/web/BrowserVideo.js)
  iv_add_js_library(iv_platform src/web/BrowserWindow.js)
  iv_add_js_library(iv_platform src/web/BrowserWorker.js)
  iv_add_js_library(iv_platform src/web/PageTitle.js)
endif()
