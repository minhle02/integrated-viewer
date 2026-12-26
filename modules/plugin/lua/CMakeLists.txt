# One Lua state for each plugin, with the sandbox, the limits and the bindings
# that build the tree of components. No Dear ImGui, and nothing of scrcpy. Lua's
# headers are for the sources of this module only.
iv_add_module(iv_plugin_lua
  SOURCES
    src/AssetBindings.cpp
    src/Bindings.cpp
    src/ComponentBindings.cpp
    src/LuaPlugin.cpp
    src/OptionBindings.cpp
    src/Sandbox.cpp
    src/StreamBindings.cpp
    src/TaskScheduler.cpp
  DEPS iv_plugin_core iv_base)
target_link_libraries(iv_plugin_lua PRIVATE iv_lua)
target_include_directories(iv_plugin_lua PRIVATE src)
