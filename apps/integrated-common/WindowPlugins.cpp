#include "WindowPlugins.h"

#include <algorithm>
#include <utility>

namespace iv::apps {
namespace {

// The plugin of the host that has the name, or null.
plugin::LuaPlugin* pluginNamed(const plugin::PluginHost& i_host,
                               const std::string_view i_name) {
  for (const auto& plugin : i_host.plugins()) {
    if (plugin->manifest().name == i_name) {
      return plugin.get();
    }
  }
  return nullptr;
}

// The entry of one option of a plugin.
options::OptionEntry entryOf(const plugin::PluginHost& i_host,
                             const std::string& i_plugin,
                             const options::OptionSpec& i_spec) {
  const plugin::PluginHost* const host = &i_host;
  return {.spec = i_spec,
          .read = [host, name = std::string(i_plugin),
                   key = std::string(i_spec.key),
                   fallback = i_spec.fallback]() -> options::OptionValue {
            const plugin::LuaPlugin* const found = pluginNamed(*host, name);
            const auto value =
                found != nullptr ? found->option(key) : std::nullopt;
            return value.value_or(fallback);
          },
          .write = [host, name = std::string(i_plugin),
                    key = std::string(i_spec.key)](
                       const options::OptionValue& i_value)
              -> std::expected<void, std::string> {
            plugin::LuaPlugin* const found = pluginNamed(*host, name);
            if (found == nullptr) {
              return std::unexpected("The plugin is gone");
            }
            auto kept = found->setOption(key, i_value);
            if (kept) {
              found->optionChanged(key, i_value);
            }
            return kept;
          },
          .reset =
              [host, name = std::string(i_plugin),
               key = std::string(i_spec.key), fallback = i_spec.fallback] {
                if (plugin::LuaPlugin* const found = pluginNamed(*host, name)) {
                  found->resetOption(key);
                  found->optionChanged(key, fallback);
                }
              }};
}

}  // namespace

WindowPlugins::WindowPlugins(std::vector<std::filesystem::path> i_folders,
                             adbdevicejobs::AdbDeviceJobsHub& o_jobs,
                             Window i_window, kvstorage::Store* const o_store,
                             std::unique_ptr<plugin::AssetSource> i_assets)
    : m_redrawWithin(std::move(i_window.redrawWithin)),
      m_adb(o_jobs, std::move(i_window.serial), std::move(i_window.wake)),
      m_host(std::move(i_folders), {}, std::move(i_assets), o_store) {
  m_host.setAdbDeviceChannel(&m_adb);
  buildCatalog();
}

void WindowPlugins::tick() {
  m_host.tick();
  if (m_host.generation() != m_built) {
    buildCatalog();
  }
  if (const auto wake = m_host.nextWake(); wake && m_redrawWithin) {
    m_redrawWithin(static_cast<uint32_t>(wake->count()));
  }
}

void WindowPlugins::setAppParts(std::vector<options::OptionPart> i_parts) {
  m_appParts = std::move(i_parts);
  buildCatalog();
}

void WindowPlugins::buildCatalog() {
  std::vector<options::OptionPart> parts = m_appParts;
  for (const auto& plugin : m_host.plugins()) {
    // A plugin that is off, or that failed, shows no options.
    const auto& specs = plugin->registry().options;
    if (plugin->isOff() || plugin->error() || specs.empty()) {
      continue;
    }
    options::OptionPart part{.id = plugin->manifest().name,
                             .title = plugin->manifest().title,
                             .entries = {}};
    part.entries.reserve(specs.size());
    for (const options::OptionSpec& spec : specs) {
      part.entries.push_back(entryOf(m_host, part.id, spec));
    }
    parts.push_back(std::move(part));
  }
  m_catalog.setParts(std::move(parts));
  m_built = m_host.generation();
}

std::vector<settingspage::PluginRow> WindowPlugins::pluginRows() const {
  std::vector<settingspage::PluginRow> rows;
  rows.reserve(m_host.plugins().size());
  for (const auto& plugin : m_host.plugins()) {
    settingspage::PluginRow row{.name = plugin->manifest().name,
                                .title = plugin->manifest().title,
                                .where = plugin->folder().string(),
                                .state = settingspage::PLUGIN_ROW_STATE_RUNNING,
                                .error = {},
                                .log = &plugin->log()};
    if (plugin->isOff()) {
      row.state = settingspage::PLUGIN_ROW_STATE_OFF;
    } else if (plugin->error()) {
      row.state = settingspage::PLUGIN_ROW_STATE_FAILED;
      row.error = plugin->error()->message;
    }
    rows.push_back(std::move(row));
  }
  return rows;
}

void WindowPlugins::setOff(const std::string_view i_name, const bool i_off) {
  m_host.setOff(i_name, i_off);
  buildCatalog();
}

void WindowPlugins::reload() {
  m_host.reload();
  buildCatalog();
}

}  // namespace iv::apps
