#include "ConfigSettingsParts.h"

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include "ThemeSettings.h"
#include "iv/config/app/PendingImport.h"
#include "iv/logcat/app/AppSettings.h"
#include "iv/plugin/host/KvOptionStore.h"
#include "iv/plugin/host/LogcatPanelSettings.h"
#include "iv/plugin/host/PanelSettings.h"
#include "iv/plugin/host/PluginListSettings.h"

namespace iv::apps {
namespace {

constexpr std::string_view THEME_KEY = "theme";
constexpr std::string_view OFF_KEY = "off";
constexpr std::string_view MODE_KEY = "mode";
constexpr std::string_view HIDDEN_KEY = "hidden";

bool isPluginKey(const kvstorage::SettingKey& i_key) {
  if (i_key.section == plugin::PluginListSettings::SECTION) {
    return i_key.key == OFF_KEY;
  }
  if (i_key.section == plugin::PanelSettings::SECTION ||
      i_key.section == plugin::PanelSettings::SECOND_SECTION) {
    return i_key.key == MODE_KEY || i_key.key == HIDDEN_KEY;
  }
  if (i_key.section == plugin::LogcatPanelSettings::SECTION) {
    return i_key.key == HIDDEN_KEY;
  }
  return i_key.section.starts_with(plugin::KvOptionStore::SECTION_PREFIX);
}

// The sections with what an export of the plugins reads.
std::vector<config::SectionKeys> pluginSections(
    const WindowPlugins& i_plugins) {
  std::vector<config::SectionKeys> sections = {
      {std::string(plugin::PluginListSettings::SECTION),
       {std::string(OFF_KEY)}},
      {std::string(plugin::PanelSettings::SECTION),
       {std::string(MODE_KEY), std::string(HIDDEN_KEY)}},
      {std::string(plugin::PanelSettings::SECOND_SECTION),
       {std::string(MODE_KEY), std::string(HIDDEN_KEY)}},
      {std::string(plugin::LogcatPanelSettings::SECTION),
       {std::string(HIDDEN_KEY)}}};
  // The parts after those of the app are those of the plugins that are loaded.
  const std::span<const options::OptionPart> parts =
      i_plugins.catalog().parts();
  for (size_t at = i_plugins.appPartCount(); at < parts.size(); ++at) {
    config::SectionKeys section{
        std::string(plugin::KvOptionStore::SECTION_PREFIX) + parts[at].id, {}};
    for (const options::OptionEntry& entry : parts[at].entries) {
      if (!entry.spec.secret) {
        section.keys.push_back(entry.spec.key);
      }
    }
    sections.push_back(std::move(section));
  }
  return sections;
}

}  // namespace

config::SettingsPart ConfigSettingsParts::logView() {
  return {
      .title = "Log view",
      .note = "Lines of a message, table borders, recent values switch",
      .version = logcat::AppSettings::VIEW_VERSION,
      .sections =
          [] {
            config::SectionKeys section{
                std::string(logcat::AppSettings::VIEW_SECTION), {}};
            for (const std::string_view key : logcat::AppSettings::viewKeys()) {
              section.keys.emplace_back(key);
            }
            return std::vector<config::SectionKeys>{section};
          },
      .allows =
          [](const kvstorage::SettingKey& i_key) {
            return i_key.section == logcat::AppSettings::VIEW_SECTION &&
                   std::ranges::contains(logcat::AppSettings::viewKeys(),
                                         std::string_view(i_key.key));
          }};
}

config::SettingsPart ConfigSettingsParts::appearance() {
  return {.title = "Appearance",
          .note = "Theme",
          .version = ThemeSettings::VERSION,
          .sections =
              [] {
                return std::vector<config::SectionKeys>{
                    {std::string(ThemeSettings::SECTION),
                     {std::string(THEME_KEY)}}};
              },
          .allows =
              [](const kvstorage::SettingKey& i_key) {
                return i_key.section == ThemeSettings::SECTION &&
                       i_key.key == THEME_KEY;
              }};
}

config::SettingsPart ConfigSettingsParts::plugins(
    const WindowPlugins* const i_plugins) {
  return {.title = "Plugins",
          .note = "Options, plugins that are off, panel choices",
          .version = plugin::KvOptionStore::VERSION,
          .sections =
              [i_plugins] {
                return i_plugins == nullptr ? std::vector<config::SectionKeys>()
                                            : pluginSections(*i_plugins);
              },
          .allows = isPluginKey};
}

std::vector<config::SettingsPart> ConfigSettingsParts::all(
    const WindowPlugins* const i_plugins) {
  return {logView(), appearance(), plugins(i_plugins)};
}

void ConfigSettingsParts::applyPending(
    kvstorage::Store* const o_store, std::vector<config::SettingsPart> i_more) {
  if (o_store == nullptr) {
    return;
  }
  config::ConfigCatalog catalog{.lists = {}, .settings = all(nullptr)};
  for (config::SettingsPart& part : i_more) {
    catalog.settings.push_back(std::move(part));
  }
  config::PendingImport::apply(*o_store, catalog);
}

}  // namespace iv::apps
