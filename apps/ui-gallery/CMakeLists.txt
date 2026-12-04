add_executable(iv_ui_gallery ComponentsPage.cpp DemoRows.cpp Gallery.cpp Main.cpp Provider.cpp)
target_link_libraries(iv_ui_gallery PRIVATE
  iv_apps_common
  iv_ui_kit
  iv_ui_window
  iv_platform
  iv_imgui
  iv_warnings)
iv_copy_assets(iv_ui_gallery)
iv_windows_gui_app(iv_ui_gallery)
