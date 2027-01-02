# One Lua state for each plugin, with the sandbox, the limits and the bindings
# that build the tree of components. No Dear ImGui, and nothing of scrcpy. Lua's
# headers are for the sources of this module only.
iv_add_module(iv_plugin_lua
  SOURCES
    src/HelperSourceBindings.cpp
    src/ArgumentBindings.cpp
    src/AssetBindings.cpp
    src/Bindings.cpp
    src/ComponentBindings.cpp
    src/ConfigBindings.cpp
    src/FileJobs.cpp
    src/FuzzyBindings.cpp
    src/HelperBindings.cpp
    src/LogFieldBindings.cpp
    src/LogPaintBindings.cpp
    src/LogSourceBindings.cpp
    src/LogcatBindings.cpp
    src/LuaPlugin.cpp
    src/OptionBindings.cpp
    src/Sandbox.cpp
    src/StreamBindings.cpp
    src/SystemBindings.cpp
    src/TaskScheduler.cpp
    src/TempFileBindings.cpp
  DEPS iv_plugin_core iv_options iv_base)
target_link_libraries(iv_plugin_lua PRIVATE iv_lua)
target_include_directories(iv_plugin_lua PRIVATE src)

# require("flatbuffers"): the Lua runtime of FlatBuffers, in the program. Each
# file is a raw string; the largest is about 10 KB, under the limit of MSVC.
set(IV_BUILTIN_FILES
  flatbuffers.lua
  flatbuffers/binaryarray.lua
  flatbuffers/builder.lua
  flatbuffers/compat.lua
  flatbuffers/compat_5_3.lua
  flatbuffers/numTypes.lua
  flatbuffers/view.lua)
set(IV_BUILTIN_ENTRIES "")
foreach(file IN LISTS IV_BUILTIN_FILES)
  set(source ${flatbuffers_SOURCE_DIR}/lua/${file})
  file(READ ${source} text)
  string(APPEND IV_BUILTIN_ENTRIES
    "        {\"${file}\", R\"iv_lua(${text})iv_lua\"},\n")
  set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${source})
endforeach()
list(LENGTH IV_BUILTIN_FILES IV_BUILTIN_COUNT)
set(IV_FLATBUFFERS_VERSION v25.12.19)
configure_file(src/BuiltinModules.cpp.in
  ${CMAKE_CURRENT_BINARY_DIR}/BuiltinModules.cpp @ONLY)
target_sources(iv_plugin_lua PRIVATE
  ${CMAKE_CURRENT_BINARY_DIR}/BuiltinModules.cpp)
