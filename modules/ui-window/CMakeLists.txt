iv_add_module(iv_ui_window
  SOURCES
    src/Window.cpp
  DEPS iv_base)
# Not in the public header, so users of the window do not get them from here.
target_link_libraries(iv_ui_window PRIVATE iv_imgui SDL3::SDL3)
