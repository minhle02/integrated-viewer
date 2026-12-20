#include "iv/plugin/host/PluginHost.h"

#include <algorithm>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

#include "iv/base/Log.h"

namespace iv::plugin {
namespace {

constexpr const char* MANIFEST_NAME = "plugin.toml";

// The plugin folders inside a folder, by name.
std::vector<std::filesystem::path> subfolders(
    const std::filesystem::path& i_folder) {
  std::vector<std::filesystem::path> found;
  std::error_code error;
  for (std::filesystem::directory_iterator it(i_folder, error), end;
       !error && it != end; it.increment(error)) {
    std::error_code kind;
    if (it->is_directory(kind) && !kind &&
        std::filesystem::exists(it->path() / MANIFEST_NAME, kind)) {
      found.push_back(it->path());
    }
  }
  std::ranges::sort(found);
  return found;
}

std::unique_ptr<LuaPlugin> loadFolder(const std::filesystem::path& i_folder,
                                      const Limits& i_limits) {
  Manifest named;
  named.id = i_folder.filename().string();
  named.name = named.id;
  std::ifstream stream(i_folder / MANIFEST_NAME, std::ios::binary);
  const std::string text{std::istreambuf_iterator<char>(stream),
                         std::istreambuf_iterator<char>()};
  if (!stream && text.empty()) {
    return LuaPlugin::broken(
        named, {base::ERROR_CODE_IO, "plugin.toml could not be read"});
  }
  auto manifest = ManifestParser::parse(text);
  if (!manifest) {
    return LuaPlugin::broken(named, manifest.error());
  }
  return LuaPlugin::load(*manifest, i_folder, i_limits);
}

}  // namespace

PluginHost::PluginHost(std::vector<std::filesystem::path> i_folders,
                       const Limits& i_limits)
    : m_folders(std::move(i_folders)), m_limits(i_limits) {
  reload();
}

void PluginHost::reload() {
  // The old plugins end first: their Lua states go before the new ones start.
  m_plugins.clear();
  for (const std::filesystem::path& folder : m_folders) {
    for (const std::filesystem::path& plugin : subfolders(folder)) {
      std::unique_ptr<LuaPlugin> loaded = loadFolder(plugin, m_limits);
      IV_LOG_INFO("plugin {} from {}: {}", loaded->manifest().id,
                  plugin.string(),
                  loaded->error() ? loaded->error()->message : "loaded");
      const auto same = std::ranges::find_if(
          m_plugins, [&loaded](const std::unique_ptr<LuaPlugin>& i_other) {
            return i_other->manifest().id == loaded->manifest().id;
          });
      if (same != m_plugins.end()) {
        *same = std::move(loaded);
      } else {
        m_plugins.push_back(std::move(loaded));
      }
    }
  }
  ++m_generation;
}

std::span<const std::unique_ptr<LuaPlugin>> PluginHost::plugins() const {
  return m_plugins;
}

uint64_t PluginHost::generation() const { return m_generation; }

}  // namespace iv::plugin
