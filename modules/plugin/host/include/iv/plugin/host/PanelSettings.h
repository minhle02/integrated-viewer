#pragma once

#include <cstdint>
#include <string_view>

#include "iv/kvstorage/Store.h"
#include "iv/plugin/core/PanelChoice.h"

namespace iv::plugin {

// The choice of the extension panel between runs, and where it is kept: the
// section plugins.panel. It is the only part of the app that knows the names
// of its keys.
class PanelSettings {
 public:
  static constexpr int64_t VERSION = 1;
  static constexpr std::string_view SECTION = "plugins.panel";

  // The choice that the store has. A mode that is not "grid" or "single" is
  // Grid. With no store, or no section: Grid, and no plugin chosen.
  static PanelChoice read(const kvstorage::Store* i_store);

  // Keeps the choice. An empty chosen id removes the key.
  static void write(kvstorage::Store& o_store, const PanelChoice& i_choice);
};

}  // namespace iv::plugin
