# What the two integrated apps share: the links to the scrcpy and terminal
# features, their start by themselves, the display of the second mirror, the
# plugins' window over each mirror, the commands of the shell, its layout and
# the alignment of each mirror between runs, the question of its dialog, and
# the buttons that a site adds to the rail. These are the only parts that know
# the menu bar and all the features. The plugins of a window, with the device
# that the device bar chose, are here too, with the parts of the settings page
# and what its commands do.
add_library(iv_apps_integrated STATIC
  AppearancePart.cpp AutoStart.cpp ConnectionPart.cpp LayoutQuestion.cpp LayoutSettings.cpp
  MirrorAlign.cpp PanelOverlay.cpp RailButtons.cpp ScrcpyLink.cpp
  SecondDisplay.cpp SettingsPageEffects.cpp ShellEffects.cpp TerminalLink.cpp
  WindowAdbDeviceChannel.cpp WindowLogPainter.cpp WindowPlugins.cpp)
target_include_directories(iv_apps_integrated PUBLIC .)
target_link_libraries(iv_apps_integrated
  PUBLIC iv_adb_device_jobs iv_apps_common iv_integrated_app iv_integrated_ui iv_kvstorage
         iv_logcat_app iv_logcat_core iv_logcat_ui iv_mvu iv_options iv_platform iv_plugin_core iv_plugin_helper
         iv_plugin_host iv_plugin_ui iv_ports iv_scrcpy_app iv_scrcpy_core iv_scrcpy_ui
         iv_settings_page_app iv_settings_page_ui iv_terminal_app iv_ui_kit
  PRIVATE iv_warnings)
