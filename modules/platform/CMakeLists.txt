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
  DEPS iv_adb iv_io iv_ports)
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
    src/DiskFolders.cpp
    src/DiskKvBackend.cpp
    src/FileConcat.cpp)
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
    src/ProcessServerLauncherPosix.cpp
    src/ProcessStarterPosix.cpp
    src/SocketTransportPosix.cpp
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
    src/ProcessServerLauncherWindows.cpp
    src/ProcessStarterWindows.cpp
    src/SocketTransportWindows.cpp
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
    src/web/BrowserRemote.cpp
    src/web/BrowserTransport.cpp
    src/web/BrowserVideo.cpp
    src/web/BrowserWindow.cpp
    src/web/OpfsCacheStore.cpp
    src/web/OpfsTempFileStore.cpp
    src/web/PageTitle.cpp
    src/web/PickedFiles.cpp
    src/web/ProgramLoopBrowser.cpp
    src/web/RemoteFilePicker.cpp
    src/web/RemoteHostFiles.cpp)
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
  iv_add_js_library(iv_platform src/web/BrowserRemote.js)
  iv_add_js_library(iv_platform src/web/BrowserVideo.js)
  iv_add_js_library(iv_platform src/web/BrowserWindow.js)
  iv_add_js_library(iv_platform src/web/PageTitle.js)
endif()
