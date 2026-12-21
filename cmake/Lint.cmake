# Targets: format (rewrite), format-check (verify) and tidy (static analysis).
find_program(IV_CLANG_FORMAT clang-format)
find_program(IV_CLANG_TIDY clang-tidy HINTS /opt/homebrew/opt/llvm/bin /usr/local/opt/llvm/bin)

file(GLOB_RECURSE IV_HEADERS CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/modules/*.h"
  "${PROJECT_SOURCE_DIR}/apps/*.h"
  "${PROJECT_SOURCE_DIR}/tests/*.h"
  "${PROJECT_SOURCE_DIR}/bench/*.h")
file(GLOB_RECURSE IV_SOURCES CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/modules/*.cpp"
  "${PROJECT_SOURCE_DIR}/apps/*.cpp"
  "${PROJECT_SOURCE_DIR}/tests/*.cpp"
  "${PROJECT_SOURCE_DIR}/bench/*.cpp")

if(IV_CLANG_FORMAT)
  add_custom_target(format
    COMMAND ${IV_CLANG_FORMAT} -i ${IV_HEADERS} ${IV_SOURCES}
    VERBATIM)
  add_custom_target(format-check
    COMMAND ${IV_CLANG_FORMAT} --dry-run --Werror ${IV_HEADERS} ${IV_SOURCES}
    VERBATIM)
endif()

# A webview build has no tests, and is linted all the same.
if(IV_CLANG_TIDY AND (BUILD_TESTING OR (EMSCRIPTEN AND NOT IV_WEB_THREADS)))
  # tests/boundaries holds code that must not compile.
  set(IV_TIDY_SOURCES ${IV_SOURCES})
  list(FILTER IV_TIDY_SOURCES EXCLUDE REGEX "/tests/boundaries/")
  # A build knows how to compile only its own platform's files. Those for the
  # browser are in folders named web, and the web build's tidy checks them;
  # those of the webview build are in apps/logcat-webview.
  set(IV_WEB_FILES "/(apps|src|tests/[^/]+)/(web|webview)/")
  set(IV_TIDY_ARGS)
  if(EMSCRIPTEN)
    if(IV_WEB_THREADS)
      list(FILTER IV_TIDY_SOURCES INCLUDE REGEX "/(apps|src|tests/[^/]+)/web/")
    else()
      list(FILTER IV_TIDY_SOURCES INCLUDE REGEX "/apps/logcat-webview/")
    endif()
    # clang-tidy is not Emscripten's own clang, so it is told what em++ would
    # have added.
    set(IV_TIDY_ARGS
      --extra-arg=--target=wasm32-unknown-emscripten
      --extra-arg=--sysroot=${EMSCRIPTEN_SYSROOT}
      --extra-arg=-Xclang --extra-arg=-iwithsysroot/include/compat)
    if(IV_WEB_THREADS)
      list(APPEND IV_TIDY_ARGS --extra-arg=-D__EMSCRIPTEN_SHARED_MEMORY__=1)
    endif()
  else()
    list(FILTER IV_TIDY_SOURCES EXCLUDE REGEX "${IV_WEB_FILES}")
  endif()
  add_custom_target(tidy
    COMMAND ${IV_CLANG_TIDY} --quiet -p ${CMAKE_BINARY_DIR} ${IV_TIDY_ARGS}
      ${IV_TIDY_SOURCES}
    VERBATIM)
endif()
