iv_add_module(iv_ui_window
  SOURCES
    src/Window.cpp
  DEPS iv_base)
# What waits for input and reaches the clipboard differs in a browser.
if(EMSCRIPTEN)
  target_sources(iv_ui_window PRIVATE src/web/WindowWeb.cpp)
  iv_add_js_library(iv_ui_window src/web/WindowWeb.js)
else()
  target_sources(iv_ui_window PRIVATE src/WindowDesktop.cpp src/YuvTexture.cpp)
endif()
# Not in the public header, so users of the window do not get them from here.
target_link_libraries(iv_ui_window PRIVATE iv_imgui SDL3::SDL3)
