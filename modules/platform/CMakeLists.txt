iv_add_module(iv_platform
  SOURCES
    src/StdFileSystem.cpp
    src/ThreadPool.cpp
  DEPS iv_ports)
# Windows gets its own implementation in ROADMAP.md task 3.8.
if(UNIX)
  target_sources(iv_platform PRIVATE src/MappedFilePosix.cpp)
endif()
# The bridge to the files picked in a browser.
if(EMSCRIPTEN)
  target_sources(iv_platform PRIVATE
    src/web/BrowserFilePicker.cpp
    src/web/BrowserFileSystem.cpp
    src/web/PickedFiles.cpp)
  iv_add_js_library(iv_platform src/web/BrowserFiles.js)
endif()
