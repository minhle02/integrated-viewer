# What the terminal apps with a window share: where the fonts and the settings
# are. The sources are those of iv_apps_common, which is not linked here: it
# brings the logcat viewer along, and the terminal must not depend on that.
add_library(iv_apps_terminal STATIC
  ../common/BundledFonts.cpp ../common/SettingsFolder.cpp)
target_include_directories(iv_apps_terminal PUBLIC ../common)
target_link_libraries(iv_apps_terminal
  PUBLIC iv_ui_kit iv_platform
  PRIVATE SDL3::SDL3 iv_warnings)
