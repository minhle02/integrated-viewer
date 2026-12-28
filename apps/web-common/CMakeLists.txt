# What every web page uses: the buttons that a site adds to the rail, the
# plugins that a site offers, the fix of the canvas at some display scales, the
# service worker that makes a page cross-origin isolated, and the decoder of the
# .xz files that the pages fetch in place of their apps' .wasm and .data.

# The decoder, XZ Embedded, as a small module of its own. It is built with
# emcc alone: the flags that this project gives every target, such as -pthread,
# are not for it.
set(IV_XZ_SOURCES
  ${xz_embedded_SOURCE_DIR}/linux/lib/xz/xz_crc32.c
  ${xz_embedded_SOURCE_DIR}/linux/lib/xz/xz_crc64.c
  ${xz_embedded_SOURCE_DIR}/linux/lib/xz/xz_dec_lzma2.c
  ${xz_embedded_SOURCE_DIR}/linux/lib/xz/xz_dec_stream.c)
set(IV_XZ_DECODER_WASM ${CMAKE_CURRENT_BINARY_DIR}/XzDecoder.wasm)
add_custom_command(OUTPUT ${IV_XZ_DECODER_WASM}
  COMMAND ${CMAKE_C_COMPILER} -Oz -fno-exceptions
    # The checks that xz may use: CRC64 is xz's default. Only the single-call
    # mode, which needs no dictionary.
    -DXZ_USE_CRC64 -DXZ_DEC_SINGLE
    -I${xz_embedded_SOURCE_DIR}/userspace
    -I${xz_embedded_SOURCE_DIR}/linux/include/linux
    -I${xz_embedded_SOURCE_DIR}/linux/lib/xz
    # A module with no main and no runtime: XzDecoder.js calls _initialize.
    --no-entry -sMALLOC=emmalloc -sALLOW_MEMORY_GROWTH -sMAXIMUM_MEMORY=2GB
    -sSTACK_SIZE=64KB
    -sEXPORTED_FUNCTIONS=_malloc,_free,_ivXzUnpackedSize,_ivXzUnpack
    -o ${IV_XZ_DECODER_WASM}
    ${CMAKE_CURRENT_SOURCE_DIR}/XzDecoder.cpp ${IV_XZ_SOURCES}
  DEPENDS XzDecoder.cpp ${IV_XZ_SOURCES}
  COMMENT "Building the xz decoder of the web pages"
  VERBATIM)
set(IV_XZ_DECODER_JS ${CMAKE_CURRENT_BINARY_DIR}/XzDecoder.js)
add_custom_command(OUTPUT ${IV_XZ_DECODER_JS}
  COMMAND ${CMAKE_COMMAND} -DWASM=${IV_XZ_DECODER_WASM}
    -DTEMPLATE=${CMAKE_CURRENT_SOURCE_DIR}/XzDecoder.js.in
    -DOUTPUT=${IV_XZ_DECODER_JS}
    -P ${PROJECT_SOURCE_DIR}/cmake/EmbedWasm.cmake
  DEPENDS ${IV_XZ_DECODER_WASM} XzDecoder.js.in
    ${PROJECT_SOURCE_DIR}/cmake/EmbedWasm.cmake
  COMMENT "Writing XzDecoder.js"
  VERBATIM)
add_custom_target(iv_xz_decoder ALL DEPENDS ${IV_XZ_DECODER_JS})

# The scripts that every page loads, with a hash of their content in their
# names, in the stage folder web/. WebCommonNames.cmake gives the pages their
# names. See cmake/WebStage.cmake.
set(IV_WEB_COMMON_FOLDER ${CMAKE_CURRENT_BINARY_DIR}/web)
add_custom_command(OUTPUT ${IV_WEB_COMMON_NAMES}
  COMMAND ${CMAKE_COMMAND} -DFOLDER=${IV_WEB_COMMON_FOLDER}
    "-DFILES=XZ_DECODER_JS=${IV_XZ_DECODER_JS}|CANVAS_SCALE_FIX_JS=${CMAKE_CURRENT_SOURCE_DIR}/CanvasScaleFix.js|NAV_BUTTONS_JS=${CMAKE_CURRENT_SOURCE_DIR}/NavButtons.js|USER_PLUGINS_JS=${CMAKE_CURRENT_SOURCE_DIR}/UserPlugins.js"
    -DNAMES=${IV_WEB_COMMON_NAMES}
    -P ${PROJECT_SOURCE_DIR}/cmake/WebStage.cmake
  DEPENDS ${IV_XZ_DECODER_JS} CanvasScaleFix.js NavButtons.js UserPlugins.js
    ${PROJECT_SOURCE_DIR}/cmake/WebStage.cmake
  COMMENT "Writing the hashed files that every web page loads"
  VERBATIM)
add_custom_target(iv_web_common ALL DEPENDS ${IV_WEB_COMMON_NAMES})

# The folders a web server can be pointed at, one for each app:
#   cmake --install build/web-release --component web --prefix dist/web
# Each gets the shared files and the licenses of what both apps link. The
# service worker keeps its name: the pages register it by its URL.
foreach(app IN LISTS IV_WEB_APP_FOLDERS)
  iv_web_install_stage(${IV_WEB_COMMON_FOLDER} ${app})
  install(FILES CoiServiceWorker.js DESTINATION ${app} COMPONENT web)
  # The component keeps out what dependencies would install.
  install(DIRECTORY ${PROJECT_SOURCE_DIR}/assets/licenses
    DESTINATION ${app}
    COMPONENT web)
  foreach(item
      "${absl_SOURCE_DIR}/LICENSE|Abseil-Apache.txt"
      "${imgui_SOURCE_DIR}/LICENSE.txt|DearImGui-MIT.txt"
      "${re2_SOURCE_DIR}/LICENSE|RE2-BSD.txt"
      "${sdl3_SOURCE_DIR}/LICENSE.txt|SDL-Zlib.txt"
      "${tomlplusplus_SOURCE_DIR}/LICENSE|tomlplusplus-MIT.txt"
      "${xz_embedded_SOURCE_DIR}/COPYING|XZEmbedded-0BSD.txt")
    string(REPLACE "|" ";" item "${item}")
    list(GET item 0 source)
    list(GET item 1 name)
    install(FILES "${source}" DESTINATION ${app}/licenses RENAME "${name}"
      COMPONENT web)
  endforeach()
endforeach()
