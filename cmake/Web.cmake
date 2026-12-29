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

# Where apps/web-common writes the names of the shared page files, such as
# IV_XZ_DECODER_JS, for the pages. See cmake/WebStage.cmake.
set(IV_WEB_COMMON_NAMES "${PROJECT_BINARY_DIR}/apps/web-common/WebCommonNames.cmake")

# The folders of the web apps in the install of the web component. Each app has
# its page, index.html, and all that the page loads, so a site can serve either
# folder alone.
set(IV_WEB_APP_FOLDERS logcat-web integrated-web)

# Makes the page of a web app, and installs it with the files that it loads.
# See docs/features/web-file-names/DESIGN.md.
#
#   iv_web_page(<target> FOLDER <folder> PAGE <page.html.in> [FILES KEY=path...])
#
# Each time the app links, its .wasm and .data are packed into .xz files, about
# a third of their size. The page fetches those, and unpacks them with
# apps/web-common/XzDecoder.js. Then cmake/WebStage.cmake copies the app's
# .js, .wasm.xz and .data.xz, and the FILES, into the stage folder web/ with a
# hash of their content in their names, and writes the page from its template.
# The template names them as @IV_APP_JS@, @IV_APP_WASM@, @IV_APP_DATA@ and
# @IV_<KEY>@, and the shared files as WebCommonNames.cmake names them. The
# install removes the files of earlier builds, then copies web/ into <folder>.
function(iv_web_page target)
  cmake_parse_arguments(PARSE_ARGV 1 arg "" "FOLDER;PAGE" "FILES")
  set(dir "$<TARGET_FILE_DIR:${target}>")
  add_custom_command(TARGET ${target} POST_BUILD
    COMMAND ${CMAKE_COMMAND} "-DFILE=${dir}/${target}.wasm"
      -P "${PROJECT_SOURCE_DIR}/cmake/XzPack.cmake"
    COMMAND ${CMAKE_COMMAND} "-DFILE=${dir}/${target}.data"
      -P "${PROJECT_SOURCE_DIR}/cmake/XzPack.cmake"
    COMMENT "Packing ${target}.wasm and ${target}.data"
    VERBATIM)

  set(template "${CMAKE_CURRENT_SOURCE_DIR}/${arg_PAGE}")
  get_filename_component(page_name "${arg_PAGE}" NAME_WLE)
  set(folder "${CMAKE_CURRENT_BINARY_DIR}/web")
  set(page "${folder}/${page_name}")
  set(files
    "APP_JS=$<TARGET_FILE:${target}>"
    "APP_WASM=${dir}/${target}.wasm.xz"
    "APP_DATA=${dir}/${target}.data.xz"
    ${arg_FILES})
  set(extra "")
  foreach(pair IN LISTS arg_FILES)
    string(REGEX REPLACE "^[^=]+=" "" path "${pair}")
    list(APPEND extra "${path}")
  endforeach()
  # WebStage.cmake splits the list at each "|": a ";" would split the command.
  list(JOIN files "|" files)
  # The .xz files come with the link of the target, so the target stands for
  # them.
  add_custom_command(OUTPUT "${page}"
    COMMAND ${CMAKE_COMMAND} "-DFOLDER=${folder}" "-DFILES=${files}"
      "-DCOMMON=${IV_WEB_COMMON_NAMES}" "-DTEMPLATE=${template}" "-DPAGE=${page}"
      -P "${PROJECT_SOURCE_DIR}/cmake/WebStage.cmake"
    DEPENDS ${target} "${template}" "${IV_WEB_COMMON_NAMES}" ${extra}
      "${PROJECT_SOURCE_DIR}/cmake/WebStage.cmake"
    COMMENT "Writing ${page_name} and the hashed files of ${target}"
    VERBATIM)
  add_custom_target(${target}_page ALL DEPENDS "${page}")
  add_dependencies(${target}_page iv_web_common)
  iv_web_install_stage("${folder}" "${arg_FOLDER}")
endfunction()

# Installs a stage folder of cmake/WebStage.cmake into a folder of the web
# component: first removes the files that it replaces, then copies it.
function(iv_web_install_stage folder destination)
  install(CODE "execute_process(COMMAND \"${CMAKE_COMMAND}\"
    \"-DSTAGED=${folder}\" \"-DPREFIX=\$ENV{DESTDIR}\${CMAKE_INSTALL_PREFIX}/${destination}\"
    -P \"${PROJECT_SOURCE_DIR}/cmake/WebPrune.cmake\" COMMAND_ERROR_IS_FATAL ANY)"
    COMPONENT web)
  install(DIRECTORY "${folder}/" DESTINATION "${destination}" COMPONENT web)
endfunction()

# Links a JavaScript library into whatever links the target.
function(iv_add_js_library target file)
  set(path "${CMAKE_CURRENT_SOURCE_DIR}/${file}")
  target_link_options(${target} INTERFACE "SHELL:--js-library \"${path}\"")
  set_property(TARGET ${target} APPEND PROPERTY INTERFACE_LINK_DEPENDS "${path}")
endfunction()
