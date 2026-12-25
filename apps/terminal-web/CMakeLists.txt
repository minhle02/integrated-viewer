# The terminal for a browser: the shell of an Android device that the page's
# host offers. It does not link iv_apps_common, which brings the logcat viewer.
add_executable(iv_terminal_web Main.cpp)
target_link_libraries(iv_terminal_web PRIVATE
  iv_apps_terminal
  iv_device
  iv_imgui
  iv_kvstorage
  iv_platform
  iv_terminal_session
  iv_terminal_ui
  iv_ui_window
  iv_warnings)
target_link_options(iv_terminal_web PRIVATE
  # Started before main(). This page starts no thread of its own: the loop
  # runs on the main thread. Each web page has 12, so a thread that a later
  # change adds has a Worker. A thread that is not in the pool waits for the
  # loop.
  -sPTHREAD_POOL_SIZE=12
  -sENVIRONMENT=web,worker
  # The fonts, where BundledFonts looks for them.
  "SHELL:--preload-file \"${PROJECT_SOURCE_DIR}/assets/fonts@/assets/fonts\"")
file(GLOB_RECURSE IV_TERMINAL_WEB_FONTS CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/assets/fonts/*")
set_property(TARGET iv_terminal_web APPEND PROPERTY LINK_DEPENDS
  ${IV_TERMINAL_WEB_FONTS})

# The page, written from its template, and the files that it loads, with a
# hash of their content in their names. The .wasm and .data are packed.
iv_web_page(iv_terminal_web PAGE terminal.html.in)

# Beside the logcat viewer, in the same folder of the same component: the
# license of libvterm.
install(FILES "${libvterm_SOURCE_DIR}/LICENSE"
  DESTINATION licenses RENAME libvterm-MIT.txt COMPONENT web)
