# ivlogcat: the Python SDK for a host's server. It is Python only, and starts
# the program iv_logcat_host. The package is laid out in the build folder, so that a
# test or a host can use it from there:
#
#   package/ivlogcat/      the package
#   package/ivlogcat/bin/  the program iv_logcat_host
#   package/iv/            the code of the wire schemas, made by flatc
#   package/flatbuffers/   FlatBuffers' Python library, of the same version
#
# Installed, as pyproject.toml makes it, the last is a dependency instead.
set(IV_PY_PACKAGE ${CMAKE_CURRENT_BINARY_DIR}/package)

set(IV_PY_SOURCES
  ivlogcat/__init__.py
  ivlogcat/_engine.py
  ivlogcat/_file_wire.py
  ivlogcat/_frames.py
  ivlogcat/_log.py
  ivlogcat/_virtual_files.py)
set(IV_PY_COPIED)
foreach(source IN LISTS IV_PY_SOURCES)
  add_custom_command(
    OUTPUT ${IV_PY_PACKAGE}/${source}
    COMMAND ${CMAKE_COMMAND} -E copy ${CMAKE_CURRENT_SOURCE_DIR}/${source}
            ${IV_PY_PACKAGE}/${source}
    DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/${source}
    VERBATIM)
  list(APPEND IV_PY_COPIED ${IV_PY_PACKAGE}/${source})
endforeach()

# The Python code of the three schemas of the wire.
set(IV_PY_SCHEMAS
  ${PROJECT_SOURCE_DIR}/modules/logcat/wire/schema/logcat.fbs
  ${PROJECT_SOURCE_DIR}/modules/host/schema/virtual_files.fbs
  ${PROJECT_SOURCE_DIR}/modules/host/schema/log.fbs)
set(IV_PY_WIRE
  ${IV_PY_PACKAGE}/iv/logcat/wire/fb/Message.py
  ${IV_PY_PACKAGE}/iv/host/fb/Message.py
  ${IV_PY_PACKAGE}/iv/host/fb/LogRecord.py)
add_custom_command(
  OUTPUT ${IV_PY_WIRE}
  COMMAND ${IV_FLATC} --python -o ${IV_PY_PACKAGE} ${IV_PY_SCHEMAS}
  DEPENDS ${IV_PY_SCHEMAS} ${IV_FLATC_TARGET}
  COMMENT "Making the Python code of the wire schemas"
  VERBATIM)
add_custom_command(
  OUTPUT ${IV_PY_PACKAGE}/flatbuffers/__init__.py
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${flatbuffers_SOURCE_DIR}/python/flatbuffers
          ${IV_PY_PACKAGE}/flatbuffers
  VERBATIM)
# The program, next to the package's code.
set(IV_PY_PROGRAM ${IV_PY_PACKAGE}/ivlogcat/bin/iv_logcat_host${CMAKE_EXECUTABLE_SUFFIX})
add_custom_command(
  OUTPUT ${IV_PY_PROGRAM}
  COMMAND ${CMAKE_COMMAND} -E copy $<TARGET_FILE:iv_logcat_host> ${IV_PY_PROGRAM}
  DEPENDS iv_logcat_host
  VERBATIM)
add_custom_target(ivlogcat_package ALL DEPENDS
  ${IV_PY_COPIED}
  ${IV_PY_WIRE}
  ${IV_PY_PACKAGE}/flatbuffers/__init__.py
  ${IV_PY_PROGRAM})

if(BUILD_TESTING)
  file(GLOB IV_PY_TESTS CONFIGURE_DEPENDS
    ${CMAKE_CURRENT_SOURCE_DIR}/tests/test_*.py)
  add_test(NAME "Python: the SDK over the program iv_logcat_host"
    COMMAND ${Python_EXECUTABLE} -I -B -m unittest discover
            -s ${CMAKE_CURRENT_SOURCE_DIR}/tests -t ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  set_tests_properties("Python: the SDK over the program iv_logcat_host"
    PROPERTIES
      ENVIRONMENT "IV_PY_PACKAGE=${IV_PY_PACKAGE};IV_TEST_DATA=${PROJECT_SOURCE_DIR}/tests/data"
      TIMEOUT 120)
endif()

# What pyproject.toml's build puts in the wheel: the program too.
install(TARGETS iv_logcat_host RUNTIME DESTINATION ivlogcat/bin COMPONENT python
  EXCLUDE_FROM_ALL)
install(DIRECTORY ${IV_PY_PACKAGE}/ivlogcat ${IV_PY_PACKAGE}/iv DESTINATION .
  COMPONENT python EXCLUDE_FROM_ALL FILES_MATCHING PATTERN "*.py")
