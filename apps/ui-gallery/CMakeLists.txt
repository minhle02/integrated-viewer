add_executable(iv_ui_gallery ComponentsPage.cpp DemoRows.cpp Gallery.cpp Main.cpp Provider.cpp)
target_link_libraries(iv_ui_gallery PRIVATE
  iv_ui_kit
  iv_ui_window
  iv_platform
  iv_imgui
  iv_warnings)
# The fonts are read from beside the program.
add_custom_command(TARGET iv_ui_gallery POST_BUILD
  COMMAND ${CMAKE_COMMAND} -E copy_directory
    ${PROJECT_SOURCE_DIR}/assets $<TARGET_FILE_DIR:iv_ui_gallery>/assets
  VERBATIM)
