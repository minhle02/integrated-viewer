# The views of the integrated app: the rail, the shell around the device bar
# and the pages, and the layout of the Integrated page. Dear ImGui, drawn from
# the UI kit. They read the shell's state and send it messages. The device
# bar, the three widgets and the pages come in as functions to call, so nothing
# here knows a feature or a device.
iv_add_module(iv_integrated_ui
  SOURCES
    src/IntegratedView.cpp
    src/Rail.cpp
    src/ShellView.cpp
  DEPS iv_integrated_app iv_ui_kit)
# For laying out only: what is drawn comes from the kit.
target_link_libraries(iv_integrated_ui PRIVATE iv_imgui)
