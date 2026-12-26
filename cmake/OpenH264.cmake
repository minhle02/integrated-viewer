# OpenH264, Cisco's own binary: Cisco pays the H.264 licence for the binaries
# that it distributes, and not for one that we build. The program loads the
# library at run time, so the build needs only its headers, and a copy of the
# library to put beside the program.
#
# Gives, where there is a binary for the machine that builds:
#   iv_openh264            the headers, as a target
#   IV_OPENH264_LIBRARY    the library file
#   IV_OPENH264_FILE_NAME  its name, as the program looks for it
#   iv_copy_openh264(target)
# Elsewhere, such as in a browser, which decodes by itself, it gives nothing.

if(EMSCRIPTEN)
  return()
endif()

set(IV_OPENH264_VERSION 2.6.0)
set(openh264_dir ${CMAKE_BINARY_DIR}/_openh264-${IV_OPENH264_VERSION})

if(APPLE AND CMAKE_SYSTEM_PROCESSOR STREQUAL "arm64")
  set(IV_OPENH264_FILE_NAME libopenh264-${IV_OPENH264_VERSION}-mac-arm64.dylib)
  set(openh264_hash 6db362ee5abdab572311aeadb96d3f44b0617d9a4a4b9f4db4cb5ac4d968da71)
elseif(WIN32)
  set(IV_OPENH264_FILE_NAME openh264-${IV_OPENH264_VERSION}-win64.dll)
  set(openh264_hash dab5f2a872777f9a58b69bfa9fbcf20d9f82f2d6ec91383fd70bff49bd34ac9f)
else()
  message(STATUS "OpenH264: no binary for this machine")
  return()
endif()

# The headers, from the source archive of the same version. raw.githubusercontent.com
# refuses the shared addresses of CI runners now and then; github.com does not.
if(NOT EXISTS ${openh264_dir}/include/wels/codec_api.h)
  set(openh264_source ${openh264_dir}/openh264-${IV_OPENH264_VERSION}.tar.gz)
  file(DOWNLOAD
    https://github.com/cisco/openh264/archive/refs/tags/v${IV_OPENH264_VERSION}.tar.gz
    ${openh264_source}
    EXPECTED_HASH SHA256=558544ad358283a7ab2930d69a9ceddf913f4a51ee9bf1bfb9e377322af81a69
    TLS_VERIFY ON)
  file(ARCHIVE_EXTRACT INPUT ${openh264_source} DESTINATION ${openh264_dir}/source
    PATTERNS "openh264-${IV_OPENH264_VERSION}/codec/api/wels/*.h")
  file(GLOB openh264_headers
    ${openh264_dir}/source/openh264-${IV_OPENH264_VERSION}/codec/api/wels/*.h)
  file(COPY ${openh264_headers} DESTINATION ${openh264_dir}/include/wels)
  file(REMOVE_RECURSE ${openh264_dir}/source)
  file(REMOVE ${openh264_source})
endif()

set(IV_OPENH264_LIBRARY ${openh264_dir}/${IV_OPENH264_FILE_NAME})
if(NOT EXISTS ${IV_OPENH264_LIBRARY})
  file(DOWNLOAD
    http://ciscobinary.openh264.org/${IV_OPENH264_FILE_NAME}.bz2
    ${IV_OPENH264_LIBRARY}.bz2
    EXPECTED_HASH SHA256=${openh264_hash})
  # The download is a bzip2 file, which CMake cannot unpack. Windows has no
  # bunzip2 of its own: Git for Windows brings one.
  find_program(IV_BUNZIP2 bunzip2)
  if(NOT IV_BUNZIP2)
    message(WARNING "OpenH264: bunzip2 is needed to unpack the library")
    return()
  endif()
  execute_process(COMMAND ${IV_BUNZIP2} -f ${IV_OPENH264_LIBRARY}.bz2
    COMMAND_ERROR_IS_FATAL ANY)
endif()

add_library(iv_openh264 INTERFACE)
target_include_directories(iv_openh264 SYSTEM INTERFACE ${openh264_dir}/include)

# The library is read from beside the program.
function(iv_copy_openh264 target)
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
      ${IV_OPENH264_LIBRARY} $<TARGET_FILE_DIR:${target}>/${IV_OPENH264_FILE_NAME}
    VERBATIM)
endfunction()
