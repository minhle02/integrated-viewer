# The web builds, with Emscripten. Included before dependencies are added, since
# threads and exceptions have to be compiled into them too.
#
# The web app needs threads, and so a page that is cross-origin isolated. The
# webview build (the app without a UI, for a page that draws its own) has none,
# as a VSCode webview cannot be isolated.
option(IV_WEB_THREADS "Build for the browser with threads" ON)
if(EMSCRIPTEN)
  add_compile_options(-fwasm-exceptions)
  add_link_options(-fwasm-exceptions
    # Memory grows as needed, up to all that 32-bit addresses reach.
    -sALLOW_MEMORY_GROWTH -sMAXIMUM_MEMORY=4GB
    # Emscripten's default stacks are 64 KB.
    -sSTACK_SIZE=1MB)
  if(IV_WEB_THREADS)
    add_compile_options(-pthread)
    add_link_options(-pthread -sDEFAULT_PTHREAD_STACK_SIZE=1MB)
  endif()
endif()

# Packs the .wasm and .data that a web app's link makes into .xz files, about a
# third of their size, each time the app links. The page fetches those, and
# unpacks them with apps/web-common/XzDecoder.js.
function(iv_web_pack target)
  set(folder "$<TARGET_FILE_DIR:${target}>")
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} "-DFILE=${folder}/${target}.wasm"
      -P "${PROJECT_SOURCE_DIR}/cmake/XzPack.cmake"
    COMMAND ${CMAKE_COMMAND} "-DFILE=${folder}/${target}.data"
      -P "${PROJECT_SOURCE_DIR}/cmake/XzPack.cmake"
    COMMENT "Packing ${target}.wasm and ${target}.data"
    VERBATIM)
endfunction()

# Links a JavaScript library into whatever links the target.
function(iv_add_js_library target file)
  set(path "${CMAKE_CURRENT_SOURCE_DIR}/${file}")
  target_link_options(${target} INTERFACE "SHELL:--js-library \"${path}\"")
  set_property(TARGET ${target} APPEND PROPERTY INTERFACE_LINK_DEPENDS "${path}")
endfunction()
