#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <vector>

#include "iv/plugin/lua/LuaPlugin.h"

namespace iv::plugin {

// Finds the plugins in folders, and loads them. Each subfolder that has a
// plugin.toml is a plugin. A plugin that does not load is still in the list,
// with its error, and the others load. Used on the UI thread only.
class PluginHost {
 public:
  // The built-in folders come first. A plugin of a later folder replaces one of
  // an earlier folder that has the same id, in its place. A folder that does
  // not exist has no plugins.
  explicit PluginHost(std::vector<std::filesystem::path> i_folders,
                      const Limits& i_limits = {});

  // Reads all the folders again. The old plugins are gone: nothing may hold
  // them. generation() changes.
  void reload();

  std::span<const std::unique_ptr<LuaPlugin>> plugins() const;

  // Counts the loads. A user of the plugins knows by it that they are new.
  uint64_t generation() const;

 private:
  std::vector<std::filesystem::path> m_folders;
  Limits m_limits;
  std::vector<std::unique_ptr<LuaPlugin>> m_plugins;
  uint64_t m_generation = 0U;
};

}  // namespace iv::plugin
