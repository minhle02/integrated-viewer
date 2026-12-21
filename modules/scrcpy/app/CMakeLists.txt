# The app layer of the scrcpy viewer: its state, messages and updates, on the
# Elm runtime. No Dear ImGui, and no calls to the operating system.
iv_add_module(iv_scrcpy_app
  SOURCES
    src/ExecInbox.cpp
    src/MirrorEffects.cpp
    src/MirrorPluginDevice.cpp
    src/MirrorSource.cpp
    src/MirrorUpdate.cpp
  DEPS iv_scrcpy_api iv_scrcpy_core iv_mvu iv_ports
       iv_plugin_core)
