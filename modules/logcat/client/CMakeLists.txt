# The app as a UI written in another language sees it: intents as bytes in,
# state as bytes out, and the engine and the streamer at the other end of the
# caller's connection. No Dear ImGui, no engine, no calls to the system.
iv_add_module(iv_logcat_client
  SOURCES
    src/AppClient.cpp
    src/IntentReader.cpp
    src/StateWriter.cpp
    src/TableControl.cpp
  DEPS iv_logcat_app iv_bridge_rpc)

set(IV_VIEW_SCHEMA ${CMAKE_CURRENT_SOURCE_DIR}/schema/view.fbs)
set(IV_VIEW_GENERATED ${CMAKE_CURRENT_BINARY_DIR}/generated)
add_custom_command(
  OUTPUT ${IV_VIEW_GENERATED}/view_generated.h
  COMMAND ${IV_FLATC} --cpp --scoped-enums -o ${IV_VIEW_GENERATED}
          ${IV_VIEW_SCHEMA}
  DEPENDS ${IV_VIEW_SCHEMA} ${IV_FLATC_TARGET}
  COMMENT "Making the code of the view schema"
  VERBATIM)
# A target of its own, so that the tests can wait for the code too.
add_custom_target(iv_view_schema DEPENDS ${IV_VIEW_GENERATED}/view_generated.h)
add_dependencies(iv_logcat_client iv_view_schema)
# Not ours to warn about.
target_include_directories(iv_logcat_client SYSTEM PRIVATE ${IV_VIEW_GENERATED})
target_link_libraries(iv_logcat_client PRIVATE iv_flatbuffers)
set_property(GLOBAL PROPERTY IV_VIEW_GENERATED ${IV_VIEW_GENERATED})
