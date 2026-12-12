# The messages of the api as bytes, for an engine at the other end of a
# connection. The code made of the schema, and FlatBuffers, are private to it.
iv_add_module(iv_logcat_wire
  SOURCES
    src/StreamWire.cpp
    src/Wire.cpp
  DEPS iv_logcat_api)

set(IV_WIRE_SCHEMAS
  ${CMAKE_CURRENT_SOURCE_DIR}/schema/logcat.fbs
  ${CMAKE_CURRENT_SOURCE_DIR}/schema/stream.fbs)
set(IV_WIRE_GENERATED ${CMAKE_CURRENT_BINARY_DIR}/generated)
add_custom_command(
  OUTPUT ${IV_WIRE_GENERATED}/logcat_generated.h
         ${IV_WIRE_GENERATED}/stream_generated.h
  COMMAND ${IV_FLATC} --cpp --scoped-enums -o ${IV_WIRE_GENERATED}
          ${IV_WIRE_SCHEMAS}
  DEPENDS ${IV_WIRE_SCHEMAS} ${IV_FLATC_TARGET}
  COMMENT "Making the code of the wire schemas"
  VERBATIM)
target_sources(iv_logcat_wire PRIVATE
  ${IV_WIRE_GENERATED}/logcat_generated.h
  ${IV_WIRE_GENERATED}/stream_generated.h)
# Not ours to warn about.
target_include_directories(iv_logcat_wire SYSTEM PRIVATE ${IV_WIRE_GENERATED})
target_link_libraries(iv_logcat_wire PRIVATE iv_flatbuffers)
