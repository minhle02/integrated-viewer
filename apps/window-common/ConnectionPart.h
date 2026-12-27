#pragma once

#include <string_view>

#include "iv/options/OptionCatalog.h"
#include "iv/plugin/host/PluginHost.h"

namespace iv::apps {

// The part Connection of the settings page: the ADB source, which is this
// machine or a remote source of a plugin.
class ConnectionPart {
 public:
  static constexpr std::string_view ID = "connection";
  static constexpr std::string_view SOURCE_KEY = "source";

  // The choices are those of the host's plugins now. An entry keeps the host,
  // which must outlive the part.
  static options::OptionPart make(plugin::PluginHost& o_host);
};

}  // namespace iv::apps
