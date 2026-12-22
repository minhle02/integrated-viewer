# Packs the test's files as the build packs a web app's, with
# cmake/XzPack.cmake, then runs XzDecoderTest.mjs under Node, which unpacks them
# with the page's XzDecoder.js.
#
#   -DNODE=<node> -DTEST=<XzDecoderTest.mjs> -DDECODER=<XzDecoder.js>
#   -DMODULE=<a .wasm> -DDATA=<any file> -DPACK=<XzPack.cmake>
#   -DFOLDER=<a folder to work in>
file(REMOVE_RECURSE "${FOLDER}")
file(MAKE_DIRECTORY "${FOLDER}")
file(COPY_FILE "${MODULE}" "${FOLDER}/app.wasm")
file(COPY_FILE "${DATA}" "${FOLDER}/app.data")
file(WRITE "${FOLDER}/empty" "")
foreach(name app.wasm app.data empty)
  set(FILE "${FOLDER}/${name}")
  include("${PACK}")
endforeach()

execute_process(COMMAND "${NODE}" "${TEST}" "${DECODER}" "${FOLDER}"
  RESULT_VARIABLE code)
if(NOT code EQUAL 0)
  message(FATAL_ERROR "XzDecoderTest.mjs failed: ${code}")
endif()
