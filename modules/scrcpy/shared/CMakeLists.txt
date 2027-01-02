# The mirror that a backend shares, on desktop: through the helper of a mirror
# source, in the messages of mirror.fbs.
iv_add_module(iv_scrcpy_shared
  SOURCES
    src/HelperMessages.cpp
    src/SharedMirror.cpp
    src/SharedMirrorUpdate.cpp
  DEPS iv_scrcpy_api iv_scrcpy_core iv_scrcpy_mirror iv_io iv_ports)
# The code of the messages. iv_mirror_schema gives it to the tests too.
set(IV_MIRROR_GENERATED ${CMAKE_CURRENT_BINARY_DIR}/generated)
set(IV_MIRROR_SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/schema/mirror.fbs)
add_custom_command(
  OUTPUT ${IV_MIRROR_GENERATED}/mirror_generated.h
  COMMAND ${IV_FLATC} --cpp --scoped-enums -o ${IV_MIRROR_GENERATED}
    ${IV_MIRROR_SCHEMA}
  DEPENDS ${IV_MIRROR_SCHEMA} ${IV_FLATC_TARGET}
  COMMENT "Making the code of the mirror schema"
  VERBATIM)
add_custom_target(iv_mirror_schema_code
  DEPENDS ${IV_MIRROR_GENERATED}/mirror_generated.h)
add_library(iv_mirror_schema INTERFACE)
add_dependencies(iv_mirror_schema iv_mirror_schema_code)
# Not ours to warn about.
target_include_directories(iv_mirror_schema SYSTEM INTERFACE
  ${IV_MIRROR_GENERATED})
target_link_libraries(iv_mirror_schema INTERFACE iv_flatbuffers)
target_link_libraries(iv_scrcpy_shared PRIVATE iv_mirror_schema)
