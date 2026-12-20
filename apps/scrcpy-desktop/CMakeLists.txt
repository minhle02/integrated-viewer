# The scrcpy viewer for a computer: shows and controls an Android device. It
# needs OpenH264's library to decode the video, which only some systems have.
add_executable(iv_scrcpy_desktop DesktopScreen.cpp Main.cpp)
target_link_libraries(iv_scrcpy_desktop PRIVATE
  iv_apps_common
  iv_apps_scrcpy
  iv_device
  iv_openh264
  iv_platform
  iv_scrcpy_mirror
  iv_scrcpy_ui
  iv_ui_window
  iv_warnings)
target_compile_definitions(iv_scrcpy_desktop PRIVATE
  IV_OPENH264_FILE="${IV_OPENH264_FILE_NAME}"
  IV_SCRCPY_SERVER_FILE="${IV_SCRCPY_SERVER_NAME}")
iv_copy_assets(iv_scrcpy_desktop)
# The plugins that ship with the app, in the first folder that it looks in.
add_custom_command(TARGET iv_scrcpy_desktop POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${PROJECT_SOURCE_DIR}/assets/plugins
    $<TARGET_FILE_DIR:iv_scrcpy_desktop>/plugins
  VERBATIM)
iv_copy_openh264(iv_scrcpy_desktop)
iv_copy_scrcpy_server(iv_scrcpy_desktop)
iv_windows_gui_app(iv_scrcpy_desktop)
