# The extension panel: the floating window over the picture, the cards of the
# plugins in it, and what a press on them does. Dear ImGui, drawn from the UI
# kit's tokens. Nothing of scrcpy.
iv_add_module(iv_plugin_ui
  SOURCES
    src/ButtonFlags.cpp
    src/ComponentPainter.cpp
    src/ExtensionPanel.cpp
    src/ImGuiOverlayPainter.cpp
    src/OverlayCommands.cpp
    src/PanelCanvas.cpp
    src/PanelPaint.cpp
    src/RailPageView.cpp
  DEPS iv_plugin_host iv_plugin_lua iv_plugin_core iv_ui_kit)
# For drawing only: what is drawn comes from the kit's tokens.
target_link_libraries(iv_plugin_ui PRIVATE iv_imgui)
target_include_directories(iv_plugin_ui PRIVATE src)
