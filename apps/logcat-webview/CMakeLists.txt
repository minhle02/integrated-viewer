# The client as an ES module, iv_client.js and iv_client.wasm, for a page that
# draws its own UI; and the TypeScript of the schemas it and a program speak.
# The package in sdk/typescript takes both.
add_executable(iv_client Main.cpp RelayKvBackend.cpp WasmPort.cpp)
target_link_libraries(iv_client PRIVATE iv_kvstorage iv_logcat_client iv_warnings)
set(IV_PORT_LIBRARY "${CMAKE_CURRENT_SOURCE_DIR}/WasmPort.js")
target_link_options(iv_client PRIVATE
  --no-entry
  -sMODULARIZE -sEXPORT_ES6
  # Node too, for the package's tests.
  -sENVIRONMENT=web,worker,node
  -sEXPORTED_FUNCTIONS=_malloc,_free
  -sEXPORTED_RUNTIME_METHODS=HEAPU8
  # No file of the module's own: the program reads them.
  -sFILESYSTEM=0
  "SHELL:--js-library \"${IV_PORT_LIBRARY}\"")
set_property(TARGET iv_client APPEND PROPERTY LINK_DEPENDS ${IV_PORT_LIBRARY})

set(IV_TS_SCHEMAS
  ${PROJECT_SOURCE_DIR}/modules/logcat/client/schema/view.fbs
  ${PROJECT_SOURCE_DIR}/modules/host/schema/log.fbs)
set(IV_TS_STAMP ${CMAKE_CURRENT_BINARY_DIR}/ts.stamp)
add_custom_command(
  OUTPUT ${IV_TS_STAMP}
  COMMAND ${CMAKE_COMMAND} -E rm -rf ${CMAKE_CURRENT_BINARY_DIR}/ts
  COMMAND ${IV_FLATC} --ts --gen-object-api
          -o ${CMAKE_CURRENT_BINARY_DIR}/ts ${IV_TS_SCHEMAS}
  COMMAND ${CMAKE_COMMAND} -E touch ${IV_TS_STAMP}
  DEPENDS ${IV_TS_SCHEMAS} ${IV_FLATC_TARGET}
  COMMENT "Making the TypeScript of the schemas"
  VERBATIM)
add_custom_target(iv_client_ts ALL DEPENDS ${IV_TS_STAMP})
