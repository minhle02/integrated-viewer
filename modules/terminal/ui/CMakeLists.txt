# The views of the terminal: Dear ImGui, drawn from the UI kit. They read the
# app's state and send it messages. The screen keeps the emulator, which only
# the UI thread may touch.
iv_add_module(iv_terminal_ui
  SOURCES
    src/KeyMap.cpp
    src/QuickDialog.cpp
    src/ScreenView.cpp
    src/TerminalParts.cpp
    src/TerminalView.cpp
    src/TerminalWidgetView.cpp
  DEPS iv_terminal_app iv_ui_kit)
# For laying out only: what is drawn comes from the kit.
target_link_libraries(iv_terminal_ui PRIVATE iv_imgui)
