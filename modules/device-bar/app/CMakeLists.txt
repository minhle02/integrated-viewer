# The app layer of the device bar: its state, messages and update, on the Elm
# runtime, and the source that brings it the devices. It knows the devices, and
# the features of an app only as links by number. No Dear ImGui, and no calls
# to the operating system.
iv_add_module(iv_device_bar_app
  SOURCES
    src/DeviceBarSource.cpp
    src/DeviceBarUpdate.cpp
  DEPS iv_mvu iv_ports)
