# What the windows with a rail and plugins share: the plugins of a window, with
# the device that the device bar chose, the parts of the settings page and what
# its commands do, the buttons that a site adds to the rail, and the whole
# window of the logcat apps. Nothing here knows the mirrors or the terminal.
add_library(iv_apps_window STATIC
  AppearancePart.cpp ConfigSettingsParts.cpp ConfigWindow.cpp
  ConnectionPart.cpp FilterSetsPart.cpp HelperEngine.cpp LogDrop.cpp LogcatPart.cpp LogcatShell.cpp
  PluginTempFiles.cpp RailButtons.cpp
  RemoteChips.cpp SettingsPageEffects.cpp WindowAdbDeviceChannel.cpp
  WindowConfigAccess.cpp
  WindowFieldSuggester.cpp WindowLogAccess.cpp WindowLogPainter.cpp WindowLogSources.cpp
  WindowLogcatPanels.cpp WindowPlugins.cpp WindowSystemAccess.cpp)
target_include_directories(iv_apps_window PUBLIC .)
target_link_libraries(iv_apps_window
  PUBLIC iv_adb_device_jobs iv_apps_common iv_bridge_rpc iv_bridge_switch iv_config_app iv_config_ui iv_integrated_app iv_integrated_ui
         iv_kvstorage iv_logcat_app iv_logcat_core iv_logcat_ui iv_mvu
         iv_options iv_platform iv_plugin_core iv_plugin_helper iv_plugin_host
         iv_plugin_ui iv_ports iv_settings_page_app iv_settings_page_ui
         iv_ui_kit iv_ui_window
  PRIVATE iv_imgui iv_warnings)
if(EMSCRIPTEN)
  target_sources(iv_apps_window PRIVATE WebConfigHost.cpp)
endif()
