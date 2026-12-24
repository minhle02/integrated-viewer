# The integrated view for a computer: the scrcpy mirror, the shell and the
# log of one Android device in one window, with one menu bar. It needs
# OpenH264's library to decode the video, which only some systems have.
# The picture is drawn as the scrcpy viewer draws it, and the Logcat page opens
# and saves files as the logcat viewer does, so their sources are shared.
add_executable(iv_integrated_desktop
  ../logcat-desktop/DesktopHost.cpp ../logcat-desktop/DesktopVolumes.cpp
  ../scrcpy-desktop/DesktopScreen.cpp IntegratedOptions.cpp Main.cpp)
target_include_directories(iv_integrated_desktop PRIVATE ../logcat-desktop
  ../scrcpy-desktop)
target_link_libraries(iv_integrated_desktop PRIVATE
  iv_apps_common
  iv_apps_integrated
  iv_apps_scrcpy
  iv_bridge_local
  iv_device
  iv_menu_bar_ui
  iv_integrated_ui
  iv_logcat_capture
  iv_logcat_ui
  iv_openh264
  iv_platform
  iv_scrcpy_mirror
  iv_scrcpy_ui
  iv_terminal_session
  iv_terminal_ui
  iv_ui_window
  iv_warnings)
target_compile_definitions(iv_integrated_desktop PRIVATE
  IV_OPENH264_FILE="${IV_OPENH264_FILE_NAME}"
  IV_SCRCPY_SERVER_FILE="${IV_SCRCPY_SERVER_NAME}")
iv_copy_assets(iv_integrated_desktop)
iv_copy_plugins(iv_integrated_desktop)
iv_copy_openh264(iv_integrated_desktop)
iv_copy_scrcpy_server(iv_integrated_desktop)
iv_windows_gui_app(iv_integrated_desktop)
