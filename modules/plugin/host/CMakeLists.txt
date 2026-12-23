# Finds the plugins in folders, loads them, and loads them again on request. A
# plugin that does not load does not stop the others. Keeps the choice of the
# extension panel in the user's settings.
iv_add_module(iv_plugin_host
  SOURCES src/FolderAssetSource.cpp src/PanelSettings.cpp src/PluginHost.cpp
  DEPS iv_plugin_lua iv_plugin_core iv_kvstorage iv_base)
