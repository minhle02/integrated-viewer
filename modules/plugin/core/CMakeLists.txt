# The plugins of the scrcpy viewer, as data: the manifest, the tree of
# components and its layout, the columns of the panel, the geometry of the
# rotary control, the actions, the ports to the device and to the option values,
# the log of a plugin, what a plugin registers, and the tables of key names and
# icon names. No Lua, no Dear ImGui, and nothing of scrcpy. Only
# src/Manifest.cpp sees toml++.
iv_add_module(iv_plugin_core
  SOURCES
    src/CardFlow.cpp
    src/ComponentKinds.cpp
    src/CustomCanvas.cpp
    src/IconNames.cpp
    src/KeyNames.cpp
    src/Layout.cpp
    src/Manifest.cpp
    src/OptionStore.cpp
    src/OverlayScene.cpp
    src/PluginLog.cpp
    src/ProgramSearch.cpp
    src/RotaryGeometry.cpp
    src/SliderGeometry.cpp
  DEPS iv_options iv_base iv_table_model)
target_link_libraries(iv_plugin_core PRIVATE iv_tomlplusplus)
# The generated tables, for the sources in its folder.
target_include_directories(iv_plugin_core PRIVATE src)
