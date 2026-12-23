# Finds the plugins in folders, loads them, and loads them again on request. A
# plugin that does not load does not stop the others.
iv_add_module(iv_plugin_host
  SOURCES src/FolderAssetSource.cpp src/PluginHost.cpp
  DEPS iv_plugin_lua iv_plugin_core iv_base)
