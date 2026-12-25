add_executable(iv_logcat_desktop ../integrated-desktop/DesktopHost.cpp
  ../integrated-desktop/DesktopVolumes.cpp Main.cpp Options.cpp Provider.cpp)
target_include_directories(iv_logcat_desktop PRIVATE ../integrated-desktop)
target_link_libraries(iv_logcat_desktop PRIVATE
  iv_apps_common
  iv_bridge_local
  iv_device
  iv_logcat_capture
  iv_logcat_ui
  iv_ui_window
  iv_warnings)
iv_copy_assets(iv_logcat_desktop)
iv_windows_gui_app(iv_logcat_desktop)
