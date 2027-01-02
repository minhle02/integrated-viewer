# What the two integrated apps share: the links to the scrcpy and terminal
# features, their start by themselves, the display of the second mirror, the
# plugins' window over each mirror, the commands of the shell, its layout and
# the alignment of each mirror between runs, the source of the mirrors, and the question of its dialog.
# These are the only parts that know the menu bar and all the features. The
# plugins of a window and the settings page are in window-common.
add_library(iv_apps_integrated STATIC
  AutoStart.cpp IntegratedCatalog.cpp LayoutQuestion.cpp LayoutSettings.cpp MirrorAlign.cpp
  MirrorSourceChoice.cpp PanelOverlay.cpp QuickGroupsPart.cpp ScrcpyLink.cpp SecondDisplay.cpp
  ShellEffects.cpp TerminalLink.cpp)
target_include_directories(iv_apps_integrated PUBLIC .)
target_link_libraries(iv_apps_integrated
  PUBLIC iv_apps_window iv_config_app iv_scrcpy_app iv_scrcpy_core iv_scrcpy_ui
         iv_terminal_app iv_terminal_ui
  PRIVATE iv_warnings)
