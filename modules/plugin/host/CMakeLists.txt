# Finds the plugins in folders and in packs (.ivplugin, unpacked into a cache
# folder), loads them, and loads them again on request. A plugin that does not
# load does not stop the others. Keeps the choice of the extension panel, the
# values of the options and the plugins that are off in the user's settings.
iv_add_module(iv_plugin_host
  SOURCES
    src/ConnectionSettings.cpp
    src/FolderAssetSource.cpp
    src/KvOptionStore.cpp
    src/PackUnpacker.cpp
    src/LogcatPanelSettings.cpp
    src/PanelSettings.cpp
    src/PluginArguments.cpp
    src/PluginHost.cpp
    src/PluginListSettings.cpp
  DEPS iv_plugin_lua iv_plugin_core iv_kvstorage iv_base)
# Only src/PackUnpacker.cpp sees miniz.
target_link_libraries(iv_plugin_host PRIVATE iv_miniz)
