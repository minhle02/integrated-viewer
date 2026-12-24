# Tests cmake/WebPrune.cmake, which removes from an install folder the files
# that a stage folder of cmake/WebStage.cmake replaces.
#
#   cmake -DPRUNE=<WebPrune.cmake> -DFOLDER=<a folder to work in> -P WebPruneTest.cmake
cmake_minimum_required(VERSION 3.28)
file(REMOVE_RECURSE "${FOLDER}")
set(staged "${FOLDER}/web")
set(prefix "${FOLDER}/dist")
file(MAKE_DIRECTORY "${staged}" "${prefix}/licenses")

foreach(name iv_logcat_web-a07e42.wasm.xz XzDecoder-c81f07.js logcat.html)
  file(WRITE "${staged}/${name}" "new")
endforeach()
set(removed
  iv_logcat_web-91c3d0.wasm.xz  # an earlier build
  iv_logcat_web.wasm.xz         # a build before hashed names
  XzDecoder-02b4e9.js
  XzDecoder.js)
set(kept
  iv_logcat_web-a07e42.wasm.xz  # the same name: the install copies it again
  iv_logcat_web-3f9a1c.js       # another tail
  iv_logcat_web2-91c3d0.wasm.xz # another stem
  iv_scrcpy_web-77aa01.wasm.xz
  iv_logcat_web-91c3d.wasm.xz   # 5 digits: not a hashed name
  iv_logcat_web-ABCDEF.wasm.xz  # upper case: not a hashed name
  host.js
  logcat.html
  CoiServiceWorker.js
  licenses/RE2-BSD.txt)
foreach(name IN LISTS removed kept)
  file(WRITE "${prefix}/${name}" "old")
endforeach()

execute_process(COMMAND "${CMAKE_COMMAND}" "-DSTAGED=${staged}" "-DPREFIX=${prefix}"
  -P "${PRUNE}" RESULT_VARIABLE code OUTPUT_QUIET)
if(NOT code EQUAL 0)
  message(FATAL_ERROR "WebPruneTest: WebPrune.cmake failed: ${code}")
endif()
foreach(name IN LISTS removed)
  if(EXISTS "${prefix}/${name}")
    message(FATAL_ERROR "WebPruneTest: ${name} is still there")
  endif()
endforeach()
foreach(name IN LISTS kept)
  if(NOT EXISTS "${prefix}/${name}")
    message(FATAL_ERROR "WebPruneTest: ${name} was removed")
  endif()
endforeach()

# A relative prefix, as `cmake --install --prefix dist/web` gives it.
file(WRITE "${prefix}/XzDecoder.js" "old")
execute_process(COMMAND "${CMAKE_COMMAND}" "-DSTAGED=${staged}" "-DPREFIX=dist"
  -P "${PRUNE}" WORKING_DIRECTORY "${FOLDER}" RESULT_VARIABLE code OUTPUT_QUIET)
if(NOT code EQUAL 0 OR EXISTS "${prefix}/XzDecoder.js")
  message(FATAL_ERROR "WebPruneTest: a relative prefix removed nothing: ${code}")
endif()

# A first install: the folder is not there yet.
execute_process(COMMAND "${CMAKE_COMMAND}" "-DSTAGED=${staged}"
  "-DPREFIX=${FOLDER}/not-there" -P "${PRUNE}" RESULT_VARIABLE code OUTPUT_QUIET)
if(NOT code EQUAL 0)
  message(FATAL_ERROR "WebPruneTest: WebPrune.cmake failed on a new folder: ${code}")
endif()
