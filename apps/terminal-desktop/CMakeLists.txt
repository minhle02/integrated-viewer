# The terminal for a computer: the shell of an Android device, with quick
# commands. It does not link iv_apps_common, which brings the logcat viewer.
add_executable(iv_terminal_desktop Main.cpp)
target_link_libraries(iv_terminal_desktop PRIVATE
  iv_apps_terminal
  iv_device
  iv_kvstorage
  iv_platform
  iv_terminal_session
  iv_terminal_ui
  iv_ui_window
  iv_warnings)
iv_copy_assets(iv_terminal_desktop)
iv_windows_gui_app(iv_terminal_desktop)
