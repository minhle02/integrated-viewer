# The views of the integrated view: the device bar, the dialog that asks before
# a change of device, and the layout of the window. Dear ImGui, drawn from the
# UI kit. They read the device bar's state and send it messages. The three
# widgets come in as functions to call, so nothing here knows a feature.
iv_add_module(iv_integrated_ui
  SOURCES
    src/ChangeDeviceDialog.cpp
    src/DeviceBar.cpp
    src/IntegratedView.cpp
  DEPS iv_integrated_app iv_ui_kit)
# For laying out only: what is drawn comes from the kit.
target_link_libraries(iv_integrated_ui PRIVATE iv_imgui)
