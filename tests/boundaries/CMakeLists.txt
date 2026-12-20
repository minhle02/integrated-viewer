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
  "(ThreadedEngine\\.h' file not found|Cannot open include file.*ThreadedEngine\\.h|ThreadedEngine\\.h: No such file)"
  SOURCES CoreIncludesEngine.cpp
  DEPS iv_logcat_core)

# The app layer must not be able to include the engine's headers: it sees the
# api only.
iv_add_compile_failure_test(app_cannot_include_engine
  "(ThreadedEngine\\.h' file not found|Cannot open include file.*ThreadedEngine\\.h|ThreadedEngine\\.h: No such file)"
  SOURCES AppIncludesEngine.cpp
  DEPS iv_logcat_app)

# The client is what a UI in another language holds: it sees neither the engine
# nor Dear ImGui.
iv_add_compile_failure_test(client_cannot_include_engine
  "(ThreadedEngine\\.h' file not found|Cannot open include file.*ThreadedEngine\\.h|ThreadedEngine\\.h: No such file)"
  SOURCES ClientIncludesEngine.cpp
  DEPS iv_logcat_client)
iv_add_compile_failure_test(client_cannot_include_imgui
  "(imgui\\.h' file not found|Cannot open include file.*imgui\\.h|imgui\\.h: No such file)"
  SOURCES ClientIncludesImGui.cpp
  DEPS iv_logcat_client)

# Asking for a type that has no provider must stop the build.
iv_add_compile_failure_test(missing_provider_fails_build
  "no provider for this type"
  SOURCES MissingProvider.cpp
  DEPS iv_bridge_local iv_adb
  INCLUDES ${PROJECT_SOURCE_DIR}/apps/cli)

# The scrcpy app layer must not be able to include the mirror service's
# headers: it sees the api only.
iv_add_compile_failure_test(scrcpy_app_cannot_include_mirror
  "(MirrorService\\.h' file not found|Cannot open include file.*MirrorService\\.h|MirrorService\\.h: No such file)"
  SOURCES ScrcpyAppIncludesMirror.cpp
  DEPS iv_scrcpy_app)

# The scrcpy viewer and logcat know nothing of each other.
iv_add_compile_failure_test(scrcpy_app_cannot_include_logcat
  "(AppState\\.h' file not found|Cannot open include file.*AppState\\.h|AppState\\.h: No such file)"
  SOURCES ScrcpyIncludesLogcat.cpp
  DEPS iv_scrcpy_app)
iv_add_compile_failure_test(logcat_app_cannot_include_scrcpy
  "(MirrorState\\.h' file not found|Cannot open include file.*MirrorState\\.h|MirrorState\\.h: No such file)"
  SOURCES LogcatIncludesScrcpy.cpp
  DEPS iv_logcat_app)
if(TARGET iv_scrcpy_ui)
  iv_add_compile_failure_test(scrcpy_ui_cannot_include_logcat
    "(AppState\\.h' file not found|Cannot open include file.*AppState\\.h|AppState\\.h: No such file)"
    SOURCES ScrcpyIncludesLogcat.cpp
    DEPS iv_scrcpy_ui)
  iv_add_compile_failure_test(logcat_ui_cannot_include_scrcpy
    "(MirrorState\\.h' file not found|Cannot open include file.*MirrorState\\.h|MirrorState\\.h: No such file)"
    SOURCES LogcatIncludesScrcpy.cpp
    DEPS iv_logcat_ui)
endif()

# The plugin modules know nothing of scrcpy: a later app can give them its own
# device.
if(TARGET iv_plugin_ui)
  foreach(module core lua host ui)
    iv_add_compile_failure_test(plugin_${module}_cannot_include_scrcpy
      "(MirrorState\\.h' file not found|Cannot open include file.*MirrorState\\.h|MirrorState\\.h: No such file)"
      SOURCES PluginIncludesScrcpy.cpp
      DEPS iv_plugin_${module})
  endforeach()
endif()

# The terminal knows nothing of logcat or scrcpy, and they know nothing of it.
if(TARGET iv_terminal_ui)
  foreach(module app ui)
    iv_add_compile_failure_test(terminal_${module}_cannot_include_logcat
      "(AppState\\.h' file not found|Cannot open include file.*AppState\\.h|AppState\\.h: No such file)"
      SOURCES ScrcpyIncludesLogcat.cpp
      DEPS iv_terminal_${module})
    iv_add_compile_failure_test(terminal_${module}_cannot_include_scrcpy
      "(MirrorState\\.h' file not found|Cannot open include file.*MirrorState\\.h|MirrorState\\.h: No such file)"
      SOURCES LogcatIncludesScrcpy.cpp
      DEPS iv_terminal_${module})
  endforeach()
  foreach(module logcat_app scrcpy_app)
    iv_add_compile_failure_test(${module}_cannot_include_terminal
      "(TerminalState\\.h' file not found|Cannot open include file.*TerminalState\\.h|TerminalState\\.h: No such file)"
      SOURCES IncludesTerminal.cpp
      DEPS iv_${module})
  endforeach()
endif()
