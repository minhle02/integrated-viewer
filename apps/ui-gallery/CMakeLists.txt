add_executable(iv_ui_gallery Gallery.cpp Main.cpp Provider.cpp)
target_link_libraries(iv_ui_gallery PRIVATE
  iv_ui_window
  iv_platform
  iv_imgui
  iv_warnings)
