#include "WindowPlugins.h"

#include <algorithm>
#include <utility>

#include "ConnectionPart.h"
#include "iv/plugin/ui/RailPageView.h"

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
      m_host(std::move(i_folders), {}, std::move(i_assets), o_store,
             {.packs = std::move(i_window.packCache),
              .arguments = std::move(i_window.arguments)}),
      m_logPainter(m_host,
                   [this] {
                     if (m_redrawWithin) {
                       m_redrawWithin(0U);
                     }
                   }),
      m_fieldSuggester(m_host, [this] { wakeForTasks(); }),
      m_logcatPanels(m_host, o_store) {
  m_host.setAdbDeviceChannel(&m_adb);
  buildCatalog();
}

void WindowPlugins::tick() {
  if (m_logcatPanels.newFrame()) {
    m_host.reload();
  }
  m_host.tick();
  if (m_host.generation() != m_built) {
    buildCatalog();
  }
  wakeForTasks();
}

void WindowPlugins::wakeForTasks() {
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
  // Only a window that runs helpers can use a remote source.
  if (m_host.runsProcesses()) {
    options::OptionPart connection = ConnectionPart::make(m_host);
    if (m_connectionEntries) {
      for (options::OptionEntry& entry : m_connectionEntries()) {
        connection.entries.push_back(std::move(entry));
      }
    }
    parts.push_back(std::move(connection));
  }
  m_shownAppParts = parts.size();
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
  if (m_built != m_host.generation()) {
    // The plugins are new: their pages show again at the next showPage, and
    // the painter's memory is of nodes that are gone.
    m_pagesChanged = true;
    m_shown.reset();
    m_painted.clear();
  }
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

plugin::LuaPlugin* WindowPlugins::pluginNamed(
    const std::string_view i_name) const {
  return apps::pluginNamed(m_host, i_name);
}

std::vector<integrated::RailPage> WindowPlugins::railPages() const {
  std::vector<integrated::RailPage> pages;
  for (const auto& plugin : m_host.plugins()) {
    if (plugin->isOff() || plugin->error()) {
      continue;
    }
    for (const plugin::RailPageSpec& spec : plugin->registry().railPages) {
      pages.push_back(
          {.icon = spec.icon,
           .title = spec.title,
           .page = {.plugin = plugin->manifest().name, .id = spec.id}});
    }
  }
  return pages;
}

std::vector<integrated::PluginPageRef> WindowPlugins::pageRefs() const {
  std::vector<integrated::PluginPageRef> refs;
  for (integrated::RailPage& page : railPages()) {
    refs.push_back(std::move(page.page));
  }
  return refs;
}

bool WindowPlugins::takePagesChanged() {
  return std::exchange(m_pagesChanged, false);
}

std::optional<integrated::PluginPageRef> WindowPlugins::takeWantedPage() {
  std::optional<integrated::PluginPageRef> wanted;
  for (const auto& plugin : m_host.plugins()) {
    if (auto id = plugin->takeWantedPage()) {
      wanted = integrated::PluginPageRef{.plugin = plugin->manifest().name,
                                         .id = std::move(*id)};
    }
  }
  return wanted;
}

void WindowPlugins::showPage(
    const std::optional<integrated::PluginPageRef>& i_page) {
  if (i_page == m_shown) {
    return;
  }
  if (m_shown) {
    if (plugin::LuaPlugin* const plugin = pluginNamed(m_shown->plugin)) {
      plugin->hidePage(m_shown->id);
    }
  }
  m_shown = i_page;
  if (m_shown) {
    if (plugin::LuaPlugin* const plugin = pluginNamed(m_shown->plugin)) {
      plugin->showPage(m_shown->id);
    }
  }
}

void WindowPlugins::drawPage(const integrated::PluginPageRef& i_page,
                             const ui::Look& i_look) {
  plugin::RailPageView::draw(pluginNamed(i_page.plugin), i_page.id, i_look,
                             m_painted[{i_page.plugin, i_page.id}]);
}

}  // namespace iv::apps
