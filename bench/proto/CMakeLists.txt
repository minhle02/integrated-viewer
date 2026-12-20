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
# Not product code. macOS only, and off by default, as it downloads OpenH264.
#
#   cmake --preset macos-debug -DIV_BUILD_SCRCPY_PROTO=ON
#   cmake --build --preset macos-debug --target iv_scrcpy_proto
#   build/macos-debug/bench/proto/iv_scrcpy_proto --jar PATH/scrcpy-server.jar
option(IV_BUILD_SCRCPY_PROTO "Build the spike of the scrcpy viewer" OFF)
if(IV_BUILD_SCRCPY_PROTO AND APPLE AND IV_BUILD_UI)
  # Cisco's own binary: Cisco pays the H.264 licence for binaries that it
  # distributes, and not for one that we build.
  set(openh264_version 2.6.0)
  set(openh264_dir ${CMAKE_BINARY_DIR}/_openh264-${openh264_version})
  set(openh264_headers_url
    https://raw.githubusercontent.com/cisco/openh264/v${openh264_version}/codec/api/wels)
  foreach(header_and_hash
      codec_api.h=21f29b20c24f7c7946f2e243d0bc2532fb3542f6c28af338209477e70d9036c9
      codec_app_def.h=a40581a24263866dca19911928f7bc4eb354ff78d9dd56dbf0f55fc4fd923726
      codec_def.h=f974d269b5935e8dc7265b8bfc02f60e5185b4d6165d30541d2758a4506f1979
      codec_ver.h=9a241e20b7c9221a5786cccd9eae3afed91afba3525b5b9b16c2101976516f94)
    string(REPLACE "=" ";" pair ${header_and_hash})
    list(GET pair 0 header)
    list(GET pair 1 hash)
    file(DOWNLOAD ${openh264_headers_url}/${header} ${openh264_dir}/include/wels/${header}
      EXPECTED_HASH SHA256=${hash} TLS_VERIFY ON)
  endforeach()
  set(openh264_library ${openh264_dir}/libopenh264-${openh264_version}-mac-arm64.dylib)
  if(NOT EXISTS ${openh264_library})
    file(DOWNLOAD
      http://ciscobinary.openh264.org/libopenh264-${openh264_version}-mac-arm64.dylib.bz2
      ${openh264_library}.bz2
      EXPECTED_HASH SHA256=6db362ee5abdab572311aeadb96d3f44b0617d9a4a4b9f4db4cb5ac4d968da71)
    execute_process(COMMAND bunzip2 -f ${openh264_library}.bz2 COMMAND_ERROR_IS_FATAL ANY)
  endif()

  add_executable(iv_scrcpy_proto scrcpy/ScrcpyProto.cpp)
  target_include_directories(iv_scrcpy_proto SYSTEM PRIVATE ${openh264_dir}/include)
  target_compile_definitions(iv_scrcpy_proto PRIVATE
    IV_OPENH264_LIBRARY="${openh264_library}")
  target_link_libraries(iv_scrcpy_proto PRIVATE SDL3::SDL3)
endif()
