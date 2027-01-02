#include "ConnectionPart.h"

#include <algorithm>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/plugin/host/ConnectionSettings.h"

namespace iv::apps {

options::OptionPart ConnectionPart::make(plugin::PluginHost& o_host) {
  const std::string local(plugin::ConnectionSettings::LOCAL);
  std::vector<options::OptionChoice> choices{
      {.value = local, .label = "Local"}};
  for (plugin::HelperSourceChoice& source :
       o_host.sources(plugin::HELPER_SOURCE_ADB)) {
    choices.push_back(
        {.value = std::move(source.value), .label = std::move(source.title)});
  }
  // The picked source stays in the list when its plugin does not offer it.
  const std::string& picked = o_host.adbSource();
  if (std::ranges::find(choices, picked, &options::OptionChoice::value) ==
      choices.end()) {
    choices.push_back({.value = picked, .label = picked + " (missing)"});
  }
  plugin::PluginHost* const host = &o_host;
  options::OptionEntry source{
      .spec = {.key = std::string(SOURCE_KEY),
               .title = "ADB source",
               .description =
                   "Where the devices are. A switch ends each open "
                   "connection. A log stream then needs a new start.",
               .kind = options::OPTION_KIND_CHOICE,
               .fallback = local,
               .min = std::nullopt,
               .max = std::nullopt,
               .choices = std::move(choices)},
      .read = [host]() -> options::OptionValue { return host->adbSource(); },
      .write = [host](const options::OptionValue& i_value)
          -> std::expected<void, std::string> {
        if (const auto* const value = std::get_if<std::string>(&i_value)) {
          host->setAdbSource(*value);
        }
        return {};
      },
      .reset =
          [host] { host->setAdbSource(plugin::ConnectionSettings::LOCAL); }};
  std::vector<options::OptionEntry> entries;
  entries.push_back(std::move(source));
  return {.id = std::string(ID),
          .title = "Connection",
          .entries = std::move(entries)};
}

}  // namespace iv::apps
