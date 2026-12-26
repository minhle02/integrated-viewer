#include "iv/plugin/host/PluginListSettings.h"

#include <string>
#include <variant>

#include "iv/base/Log.h"

namespace iv::plugin {
namespace {

constexpr std::string_view OFF_KEY = "off";

kvstorage::SettingKey offKey() {
  return {.section = std::string(PluginListSettings::SECTION),
          .key = std::string(OFF_KEY)};
}

}  // namespace

PluginListSettings::Names PluginListSettings::readOff(
    const kvstorage::Store* const i_store) {
  Names names;
  if (i_store == nullptr) {
    return names;
  }
  for (const kvstorage::Scalar& item :
       i_store->getOr(offKey(), kvstorage::List())) {
    if (const std::string* const name = std::get_if<std::string>(&item)) {
      names.insert(*name);
    }
  }
  return names;
}

void PluginListSettings::writeOff(kvstorage::Store& o_store,
                                  const Names& i_names) {
  if (i_names.empty()) {
    o_store.remove(offKey());
    return;
  }
  o_store.setVersion(SECTION, VERSION);
  const auto stored =
      o_store.set(offKey(), kvstorage::List(i_names.begin(), i_names.end()));
  if (!stored) {
    IV_LOG_WARNING("the plugins that are off are not kept: {}",
                   stored.error().message);
  }
}

}  // namespace iv::plugin
