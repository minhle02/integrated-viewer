# The views of the device bar: the bar, and the dialog that asks before a
# change of device. Dear ImGui, drawn from the UI kit. They read the device
# bar's state and send it messages. The app gives the text of the question, so
# nothing here knows a feature.
iv_add_module(iv_device_bar_ui
  SOURCES
    src/ChangeDeviceDialog.cpp
    src/DeviceBarView.cpp
  DEPS iv_device_bar_app iv_ui_kit)
# For laying out only: what is drawn comes from the kit.
target_link_libraries(iv_device_bar_ui PRIVATE iv_imgui)
