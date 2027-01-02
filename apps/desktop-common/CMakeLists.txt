# What the desktop apps share: the choosers, the clipboard and the new windows,
# the folders of the disk, the report of a crash on Windows, the words of the
# command line, and the pictures of the window.
add_library(iv_apps_desktop STATIC
  CrashReport.cpp DesktopConfigHost.cpp DesktopDrop.cpp DesktopHost.cpp DesktopSystemCalls.cpp DesktopTempSave.cpp
  DesktopVolumes.cpp
  ForkProcess.cpp IntegratedOptions.cpp LogcatPicture.cpp WindowPicture.cpp)
target_include_directories(iv_apps_desktop PUBLIC .)
target_link_libraries(iv_apps_desktop
  PUBLIC iv_apps_common iv_apps_window iv_config_app iv_integrated_app iv_logcat_app iv_platform
         iv_ui_window
  PRIVATE iv_logcat_ui iv_ui_kit iv_warnings)
