add_executable(iv_desktop
  DesktopHost.cpp Main.cpp Options.cpp Provider.cpp PruneTask.cpp)
target_link_libraries(iv_desktop PRIVATE
  iv_apps_common
  iv_device
  iv_logcat_ui
  iv_ui_window
  iv_warnings)
iv_copy_assets(iv_desktop)
