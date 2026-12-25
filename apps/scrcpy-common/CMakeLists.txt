# What the integrated apps use for each mirror: the plugins' window over the
# picture.
add_library(iv_apps_scrcpy STATIC PanelOverlay.cpp)
target_include_directories(iv_apps_scrcpy PUBLIC .)
target_link_libraries(iv_apps_scrcpy
  PUBLIC iv_kvstorage iv_mvu iv_plugin_host iv_plugin_ui iv_scrcpy_app
         iv_scrcpy_ui
  PRIVATE iv_warnings)
