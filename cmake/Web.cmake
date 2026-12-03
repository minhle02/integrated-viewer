# The web build, with Emscripten. Included before dependencies are added, since
# threads and exceptions have to be compiled into them too.
if(EMSCRIPTEN)
  add_compile_options(-pthread -fwasm-exceptions)
  add_link_options(-pthread -fwasm-exceptions
    # Memory grows as needed, up to all that 32-bit addresses reach.
    -sALLOW_MEMORY_GROWTH -sMAXIMUM_MEMORY=4GB
    # Emscripten's default stacks are 64 KB.
    -sSTACK_SIZE=1MB -sDEFAULT_PTHREAD_STACK_SIZE=1MB)
endif()

# Links a JavaScript library into whatever links the target.
function(iv_add_js_library target file)
  set(path "${CMAKE_CURRENT_SOURCE_DIR}/${file}")
  target_link_options(${target} INTERFACE "SHELL:--js-library \"${path}\"")
  set_property(TARGET ${target} APPEND PROPERTY INTERFACE_LINK_DEPENDS "${path}")
endfunction()
