iv_add_module(iv_platform
  SOURCES
    src/StdFileSystem.cpp
    src/ThreadPool.cpp
  DEPS iv_ports)
# Windows gets its own implementation in ROADMAP.md task 3.8.
if(UNIX)
  target_sources(iv_platform PRIVATE src/MappedFilePosix.cpp)
endif()
