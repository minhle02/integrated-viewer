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
  # Started before main(): the shell has 2 threads, the daemon 1, the devices 1,
  # and room to spare. A thread that is not in the pool waits for the loop.
  -sPTHREAD_POOL_SIZE=6
  -sENVIRONMENT=web,worker
  # The fonts, where BundledFonts looks for them.
  "SHELL:--preload-file \"${PROJECT_SOURCE_DIR}/assets/fonts@/assets/fonts\"")
file(GLOB_RECURSE IV_TERMINAL_WEB_FONTS CONFIGURE_DEPENDS
  "${PROJECT_SOURCE_DIR}/assets/fonts/*")
set_property(TARGET iv_terminal_web APPEND PROPERTY LINK_DEPENDS
  ${IV_TERMINAL_WEB_FONTS})

# The page fetches the .wasm and .data packed, and unpacks them.
iv_web_pack(iv_terminal_web)

# Beside the logcat viewer, in the same folder of the same component.
install(FILES
  terminal.html
  $<TARGET_FILE:iv_terminal_web>
  $<TARGET_FILE_DIR:iv_terminal_web>/iv_terminal_web.wasm.xz
  $<TARGET_FILE_DIR:iv_terminal_web>/iv_terminal_web.data.xz
  DESTINATION .
  COMPONENT web)
install(FILES "${libvterm_SOURCE_DIR}/LICENSE"
  DESTINATION licenses RENAME libvterm-MIT.txt COMPONENT web)
