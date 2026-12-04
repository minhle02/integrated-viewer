# Each test builds a target that must fail, and passes only if the build output
# shows the expected reason.
function(iv_add_compile_failure_test name expected_error)
  cmake_parse_arguments(ARG "" "" "SOURCES;DEPS;INCLUDES" ${ARGN})
  add_library(${name} OBJECT EXCLUDE_FROM_ALL ${ARG_SOURCES})
  target_link_libraries(${name} PRIVATE ${ARG_DEPS})
  target_include_directories(${name} PRIVATE ${ARG_INCLUDES})

  add_test(NAME ${name}
    COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --config $<CONFIG> --target ${name})
  set_tests_properties(${name} PROPERTIES
    PASS_REGULAR_EXPRESSION "${expected_error}"
    RESOURCE_LOCK build_directory)
endfunction()

# core must not be able to include the engine's headers.
iv_add_compile_failure_test(core_cannot_include_engine
  "(Session\\.h' file not found|Cannot open include file.*Session\\.h|Session\\.h: No such file)"
  SOURCES CoreIncludesEngine.cpp
  DEPS iv_logcat_core)

# Asking for a type that has no provider must stop the build.
iv_add_compile_failure_test(missing_provider_fails_build
  "no provider for this type"
  SOURCES MissingProvider.cpp
  DEPS iv_logcat_engine iv_adb
  INCLUDES ${PROJECT_SOURCE_DIR}/apps/cli)
