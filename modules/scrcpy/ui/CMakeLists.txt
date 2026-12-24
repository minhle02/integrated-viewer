# The views of the scrcpy viewer: Dear ImGui, drawn from the UI kit. They read
# the app's state and send it messages, and keep none of their own.
iv_add_module(iv_scrcpy_ui
  SOURCES
    src/DisplayLabel.cpp
    src/KeyMap.cpp
    src/MirrorParts.cpp
    src/MirrorView.cpp
    src/ScrcpyWidgetView.cpp
  DEPS iv_scrcpy_app iv_ui_kit)
# For laying out only: what is drawn comes from the kit.
target_link_libraries(iv_scrcpy_ui PRIVATE iv_imgui)
