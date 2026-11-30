include(Catch)

# One executable per module, linking only that module, so a test cannot lean on
# a layer the module itself cannot see.
function(iv_add_test name)
  cmake_parse_arguments(ARG "" "" "SOURCES;DEPS" ${ARGN})
  add_executable(${name} ${ARG_SOURCES})
  target_link_libraries(${name} PRIVATE ${ARG_DEPS} Catch2::Catch2WithMain iv_warnings)
  catch_discover_tests(${name})
endfunction()

iv_add_test(iv_platform_tests
  SOURCES
    platform/StdFileSystemTest.cpp
    platform/ThreadPoolTest.cpp
  DEPS iv_platform)

iv_add_test(iv_logcat_core_tests
  SOURCES
    logcat/core/LineBitsTest.cpp
    logcat/core/LineIndexTest.cpp
    logcat/core/LogLineParserTest.cpp
  DEPS iv_logcat_core)

iv_add_test(iv_logcat_engine_tests
  SOURCES
    logcat/engine/BlockProcessorTest.cpp
    logcat/engine/BlockReaderTest.cpp
    logcat/engine/EventOutboxTest.cpp
    logcat/engine/FileSetReaderTest.cpp
    logcat/engine/InputManagerTest.cpp
    logcat/engine/LooperTest.cpp
    logcat/engine/LooperThreadTest.cpp
    logcat/engine/RowMapTest.cpp
    logcat/engine/RowReaderTest.cpp
    logcat/engine/SessionFetchTest.cpp
    logcat/engine/SessionTest.cpp
  DEPS iv_logcat_engine)

# Across modules: the engine on its own thread, with the real platform.
iv_add_test(iv_integration_tests
  SOURCES integration/SessionThreadsTest.cpp
  DEPS iv_logcat_engine iv_platform)

# End to end: providers, platform, engine and core together. Runs the tool and
# checks its exit code, output and error output. i_files are separated by '|'.
function(iv_add_cli_test name i_files code output error)
  add_test(NAME ${name}
    COMMAND ${CMAKE_COMMAND}
      "-DTOOL=$<TARGET_FILE:iv_cli>" "-DFILES=${i_files}" "-DCODE=${code}"
      "-DOUTPUT=${output}" "-DERROR=${error}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/RunCli.cmake")
endfunction()

# Four lines, of which the first does not parse.
set(IV_SAMPLE "${CMAKE_CURRENT_SOURCE_DIR}/data/Sample.log")
iv_add_cli_test(cli_loads_a_file "${IV_SAMPLE}"
  0 "files: 1[\r\n]+lines: 4[\r\n]+rows: 3" "^$")
iv_add_cli_test(cli_loads_several_files "${IV_SAMPLE}|${IV_SAMPLE}"
  0 "files: 2[\r\n]+lines: 8[\r\n]+rows: 6" "^$")
iv_add_cli_test(cli_reports_a_missing_file "${IV_SAMPLE}|missing.log|${IV_SAMPLE}"
  1 "files: 3[\r\n]+lines: 8[\r\n]+rows: 6" "missing\.log")
iv_add_cli_test(cli_needs_a_file "" 1 "^$" "usage:")

add_subdirectory(boundaries)
