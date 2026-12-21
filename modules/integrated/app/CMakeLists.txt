# The app layer of the integrated view: the device bar's state, messages and
# update, on the Elm runtime. It knows the devices and nothing of the features
# that the window shows. No Dear ImGui, and no calls to the operating system.
iv_add_module(iv_integrated_app
  SOURCES
    src/DeviceBarSource.cpp
    src/IntegratedUpdate.cpp
  DEPS iv_mvu iv_ports)
