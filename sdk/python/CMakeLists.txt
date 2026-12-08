# ivlogcat: the Python SDK for a host's server. Its native part, _ivlogcat, is
# laid out with the rest of the package in the build folder, so that a test or
# a host can use it from there:
#
#   package/ivlogcat/     the package, and its native part
#   package/iv/           the code of the wire schema, made by flatc
#   package/flatbuffers/  FlatBuffers' Python library, of the same version
#
# Installed, as pyproject.toml makes it, the last is a dependency instead.
set(IV_PY_PACKAGE ${CMAKE_CURRENT_BINARY_DIR}/package)

nanobind_add_module(_ivlogcat NB_STATIC src/Module.cpp)
# Its headers, and Python's, are not ours to warn about.
set_target_properties(nanobind-static PROPERTIES SYSTEM ON)
target_link_libraries(_ivlogcat PRIVATE iv_host iv_warnings)
set_target_properties(_ivlogcat PROPERTIES
  LIBRARY_OUTPUT_DIRECTORY ${IV_PY_PACKAGE}/ivlogcat)

set(IV_PY_SOURCES ivlogcat/__init__.py)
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

set(IV_PY_SCHEMA ${PROJECT_SOURCE_DIR}/modules/logcat/wire/schema/logcat.fbs)
add_custom_command(
  OUTPUT ${IV_PY_PACKAGE}/iv/logcat/wire/fb/Message.py
  COMMAND ${IV_FLATC} --python -o ${IV_PY_PACKAGE} ${IV_PY_SCHEMA}
  DEPENDS ${IV_PY_SCHEMA} ${IV_FLATC_TARGET}
  COMMENT "Making the Python code of the wire schema"
  VERBATIM)
add_custom_command(
  OUTPUT ${IV_PY_PACKAGE}/flatbuffers/__init__.py
  COMMAND ${CMAKE_COMMAND} -E copy_directory
          ${flatbuffers_SOURCE_DIR}/python/flatbuffers
          ${IV_PY_PACKAGE}/flatbuffers
  VERBATIM)
add_custom_target(ivlogcat_package ALL DEPENDS
  ${IV_PY_COPIED}
  ${IV_PY_PACKAGE}/iv/logcat/wire/fb/Message.py
  ${IV_PY_PACKAGE}/flatbuffers/__init__.py)
add_dependencies(_ivlogcat ivlogcat_package)

if(BUILD_TESTING)
  add_test(NAME "Python: the engine loads files through the host's files"
    COMMAND ${Python_EXECUTABLE} -I -B -m unittest discover
            -s ${CMAKE_CURRENT_SOURCE_DIR}/tests -t ${CMAKE_CURRENT_SOURCE_DIR}/tests)
  set_tests_properties("Python: the engine loads files through the host's files"
    PROPERTIES ENVIRONMENT "IV_PY_PACKAGE=${IV_PY_PACKAGE}" TIMEOUT 60)
endif()

# What pyproject.toml's build puts in the wheel.
install(TARGETS _ivlogcat LIBRARY DESTINATION ivlogcat COMPONENT python
  EXCLUDE_FROM_ALL)
install(DIRECTORY ${IV_PY_PACKAGE}/ivlogcat ${IV_PY_PACKAGE}/iv DESTINATION .
  COMPONENT python EXCLUDE_FROM_ALL FILES_MATCHING PATTERN "*.py")
