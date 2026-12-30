# The logcat app for a computer: the Logcat page and the Settings page of the
# integrated app, with its rail, its menu bar and its plugins. It needs no
# OpenH264 and no scrcpy server.
add_executable(iv_logcat_desktop Main.cpp)
target_link_libraries(iv_logcat_desktop PRIVATE
  iv_apps_common
  iv_apps_desktop
  iv_apps_window
  iv_bridge_local
  iv_device
  iv_logcat_capture
  iv_logcat_ui
  iv_platform
  iv_ui_window
  iv_warnings)
# The fonts, and the plugins that need no mirror.
iv_copy_assets(iv_logcat_desktop)
iv_copy_plugins(iv_logcat_desktop
  FOLDERS ${IV_LOGCAT_PLUGIN_FOLDERS} FILES ${IV_LOGCAT_PLUGIN_FILES})
iv_windows_gui_app(iv_logcat_desktop)
