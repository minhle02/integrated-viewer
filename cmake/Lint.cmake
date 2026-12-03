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

if(IV_CLANG_TIDY AND BUILD_TESTING)
  # tests/boundaries holds code that must not compile.
  set(IV_TIDY_SOURCES ${IV_SOURCES})
  list(FILTER IV_TIDY_SOURCES EXCLUDE REGEX "/tests/boundaries/")
  # A build knows how to compile only its own platform's files. Those for the
  # browser are in folders named web, and the web build's tidy checks them.
  set(IV_WEB_FILES "/(apps|src|tests/[^/]+)/web/")
  set(IV_TIDY_ARGS)
  if(EMSCRIPTEN)
    list(FILTER IV_TIDY_SOURCES INCLUDE REGEX "${IV_WEB_FILES}")
    # clang-tidy is not Emscripten's own clang, so it is told what em++ would
    # have added.
    set(IV_TIDY_ARGS
      --extra-arg=--target=wasm32-unknown-emscripten
      --extra-arg=--sysroot=${EMSCRIPTEN_SYSROOT}
      --extra-arg=-D__EMSCRIPTEN_SHARED_MEMORY__=1
      --extra-arg=-Xclang --extra-arg=-iwithsysroot/include/compat)
  else()
    list(FILTER IV_TIDY_SOURCES EXCLUDE REGEX "${IV_WEB_FILES}")
  endif()
  add_custom_target(tidy
    COMMAND ${IV_CLANG_TIDY} --quiet -p ${CMAKE_BINARY_DIR} ${IV_TIDY_ARGS}
      ${IV_TIDY_SOURCES}
    VERBATIM)
endif()
