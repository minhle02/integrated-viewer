#pragma once

#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <string_view>

#include "iv/kvstorage/Store.h"

namespace iv::plugin {

// The names of the plugins that the user turned off, and where they are kept:
// the key off of the section plugins.list. It is the only part of the app that
// knows the names of its section and key.
class PluginListSettings {
 public:
  using Names = std::set<std::string, std::less<>>;

  static constexpr int64_t VERSION = 1;
  static constexpr std::string_view SECTION = "plugins.list";

  // The names that are off. An item that is not text is skipped. With no
  // store, no section, or no key: none.
  static Names readOff(const kvstorage::Store* i_store);

  // Keeps the names that are off. None removes the key.
  static void writeOff(kvstorage::Store& o_store, const Names& i_names);
};

}  // namespace iv::plugin
