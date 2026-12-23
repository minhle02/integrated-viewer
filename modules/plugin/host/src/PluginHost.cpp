#include "iv/plugin/host/PluginHost.h"

#include <algorithm>
#include <expected>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

#include "iv/base/Log.h"
#include "iv/plugin/host/FolderAssetSource.h"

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

// The manifest of a plugin folder, or the manifest that names the folder and
// why the plugin cannot start.
std::expected<Manifest, std::pair<Manifest, base::Error>> readManifest(
    const std::filesystem::path& i_folder) {
  Manifest named;
  named.id = i_folder.filename().string();
  named.name = named.id;
  std::ifstream stream(i_folder / MANIFEST_NAME, std::ios::binary);
  const std::string text{std::istreambuf_iterator<char>(stream),
                         std::istreambuf_iterator<char>()};
  if (!stream && text.empty()) {
    return std::unexpected(std::pair{
        named,
        base::Error{base::ERROR_CODE_IO, "plugin.toml could not be read"}});
  }
  auto manifest = ManifestParser::parse(text);
  if (!manifest) {
    return std::unexpected(std::pair{named, manifest.error()});
  }
  return *manifest;
}

}  // namespace

PluginHost::PluginHost(std::vector<std::filesystem::path> i_folders,
                       const Limits& i_limits,
                       std::unique_ptr<AssetSource> i_assets)
    : m_folders(std::move(i_folders)),
      m_limits(i_limits),
      m_assets(i_assets ? std::move(i_assets)
                        : std::make_unique<FolderAssetSource>()) {
  loadAll();
}

void PluginHost::reload(PluginDevice& o_device) {
  // The old plugins end first: their tasks end, then their Lua states go,
  // before the new ones start.
  for (const auto& plugin : m_plugins) {
    plugin->stop(o_device);
  }
  m_plugins.clear();
  loadAll();
}

void PluginHost::loadAll() {
  for (const std::filesystem::path& folder : m_folders) {
    for (const std::filesystem::path& plugin : subfolders(folder)) {
      auto manifest = readManifest(plugin);
      const std::string& id =
          manifest ? manifest->id : manifest.error().first.id;
      const auto same = std::ranges::find_if(
          m_plugins, [&id](const std::unique_ptr<LuaPlugin>& i_other) {
            return i_other->manifest().id == id;
          });
      // A plugin that replaces one takes its place. The old one goes first,
      // so that its shapes go before the new one draws.
      const auto slot = static_cast<uint32_t>(same - m_plugins.begin());
      if (same != m_plugins.end()) {
        same->reset();
      } else {
        m_plugins.emplace_back();
        m_scene.resize(m_plugins.size());
      }
      std::unique_ptr<LuaPlugin> loaded =
          manifest
              ? LuaPlugin::load(
                    *manifest, plugin, m_limits,
                    {.slot = slot, .scene = &m_scene, .assets = m_assets.get()})
              : LuaPlugin::broken(manifest.error().first,
                                  manifest.error().second);
      IV_LOG_INFO("plugin {} from {}: {}", loaded->manifest().id,
                  plugin.string(),
                  loaded->error() ? loaded->error()->message : "loaded");
      m_plugins[slot] = std::move(loaded);
    }
  }
  m_scene.resize(m_plugins.size());
  ++m_generation;
}

bool PluginHost::pointer(const PointerEvent& i_event, const float i_shortest,
                         PluginDevice& o_device) {
  if (!m_scene.shown()) {
    m_scene.pointer(i_event, i_shortest);  // to know where a gesture is
    return false;
  }
  if (m_scene.pointer(i_event, i_shortest)) {
    return true;
  }
  for (const auto& plugin : m_plugins) {
    plugin->watch(i_event, o_device);
  }
  return false;
}

OverlayScene& PluginHost::scene() { return m_scene; }

const OverlayScene& PluginHost::scene() const { return m_scene; }

std::span<const std::unique_ptr<LuaPlugin>> PluginHost::plugins() const {
  return m_plugins;
}

uint64_t PluginHost::generation() const { return m_generation; }

void PluginHost::tick(PluginDevice& o_device, const TickInput& i_input) {
  if (!i_input.ready) {
    m_scene.endCapture(CAPTURE_END_NO_DEVICE);
  }
  // A new display size: the shapes of all plugins go, and each plugin hears
  // of it. The same size after a new mirror changes nothing.
  if (i_input.display.width != 0U && i_input.display.height != 0U &&
      i_input.display != m_display) {
    m_display = i_input.display;
    m_scene.clearAll();
    for (const auto& plugin : m_plugins) {
      plugin->resized(m_display);
    }
  }
  // An answer that no plugin waits for, as its plugin was reloaded, is
  // dropped.
  for (const ExecDone& done : o_device.takeExecDone()) {
    for (const auto& plugin : m_plugins) {
      if (plugin->finishExec(done, o_device)) {
        break;
      }
    }
  }
  if (m_plugins.empty()) {
    return;
  }
  const TimePoint budgetEnd = now() + FRAME_BUDGET;
  const size_t count = m_plugins.size();
  const size_t first = m_turn % count;
  m_turn = first + 1U;
  for (size_t step = 0U; step < count; ++step) {
    m_plugins[(first + step) % count]->tick(o_device, budgetEnd, i_input);
  }
}

std::optional<std::chrono::milliseconds> PluginHost::nextWake() const {
  std::optional<TimePoint> nearest;
  for (const auto& plugin : m_plugins) {
    const std::optional<TimePoint> wake = plugin->nextWake();
    if (wake && (!nearest || *wake < *nearest)) {
      nearest = wake;
    }
  }
  if (!nearest) {
    return std::nullopt;
  }
  const auto left =
      std::chrono::ceil<std::chrono::milliseconds>(*nearest - now());
  return std::max(left, std::chrono::milliseconds{0});
}

TimePoint PluginHost::now() const {
  return m_limits.clock ? m_limits.clock() : std::chrono::steady_clock::now();
}

}  // namespace iv::plugin
