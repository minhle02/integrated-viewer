# A prototype of the cache's block format, to measure it. Not product code.
add_executable(iv_cache_proto CacheProto.cpp)
target_link_libraries(iv_cache_proto PRIVATE iv_logcat_core libzstd_static)

# Rows of text from the columns of a block, with Highway: a prototype to measure
# whether SIMD helps. Off by default, as it fetches Highway.
#
#   cmake --preset macos-release -DIV_BUILD_SIMD_PROTO=ON
#   cmake --build --preset macos-release --target iv_rowtext_proto
#   build/macos-release/bench/proto/iv_rowtext_proto build/logs/000.log
option(IV_BUILD_SIMD_PROTO "Build the Highway prototype of rows from columns" OFF)
if(IV_BUILD_SIMD_PROTO)
  include(FetchContent)
  set(HWY_ENABLE_TESTS OFF CACHE BOOL "" FORCE)
  set(HWY_ENABLE_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(HWY_ENABLE_CONTRIB OFF CACHE BOOL "" FORCE)
  set(HWY_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(highway
    URL https://github.com/google/highway/archive/refs/tags/1.3.0.tar.gz
    URL_HASH SHA256=07b3c1ba2c1096878a85a31a5b9b3757427af963b1141ca904db2f9f4afe0bc2
    DOWNLOAD_EXTRACT_TIMESTAMP FALSE
    EXCLUDE_FROM_ALL)
  FetchContent_MakeAvailable(highway)

  add_executable(iv_rowtext_proto
    rowtext/RowTextBench.cpp
    rowtext/RowTextHighway.cpp
    rowtext/RowTextReference.cpp
    rowtext/RowTextScalar.cpp)
  target_include_directories(iv_rowtext_proto PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}/rowtext
    ${PROJECT_SOURCE_DIR}/modules/logcat/engine/src)
  target_link_libraries(iv_rowtext_proto PRIVATE iv_logcat_core iv_logcat_engine hwy)
endif()

# The literal matcher against RE2 on the messages of a log.
add_executable(iv_literal_proto LiteralBench.cpp)
target_link_libraries(iv_literal_proto PRIVATE iv_logcat_core)

# A spike of the scrcpy viewer: the protocol over the ADB server, and OpenH264.
# Not product code. macOS only, and off by default. OpenH264 comes from
# cmake/OpenH264.cmake.
#
#   cmake --preset macos-debug -DIV_BUILD_SCRCPY_PROTO=ON
#   cmake --build --preset macos-debug --target iv_scrcpy_proto
#   build/macos-debug/bench/proto/iv_scrcpy_proto --jar PATH/scrcpy-server.jar
option(IV_BUILD_SCRCPY_PROTO "Build the spike of the scrcpy viewer" OFF)
if(IV_BUILD_SCRCPY_PROTO AND APPLE AND IV_BUILD_UI AND TARGET iv_openh264)
  add_executable(iv_scrcpy_proto scrcpy/ScrcpyProto.cpp)
  target_compile_definitions(iv_scrcpy_proto PRIVATE
    IV_OPENH264_LIBRARY="${IV_OPENH264_LIBRARY}")
  target_link_libraries(iv_scrcpy_proto PRIVATE iv_openh264 SDL3::SDL3)
endif()
