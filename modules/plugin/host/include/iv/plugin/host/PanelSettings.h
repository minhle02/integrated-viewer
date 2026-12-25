#pragma once

#include <cstdint>
#include <string_view>

#include "iv/kvstorage/Store.h"
#include "iv/plugin/core/PanelChoice.h"

namespace iv::plugin {

// The choice of the extension panel between runs, and whether it is open, and
// where they are kept: the section plugins.panel, or plugins.panel-2 for the
// panel of the second mirror of the integrated apps. Each section has the same
// keys. It is the only part of the app that knows the names of its sections
// and keys.
class PanelSettings {
 public:
  static constexpr int64_t VERSION = 1;
  static constexpr std::string_view SECTION = "plugins.panel";
  static constexpr std::string_view SECOND_SECTION = "plugins.panel-2";

  // The choice that the section of the store has. A mode that is not "grid"
  // or "single" is Grid. In the hidden ids, an item that is not text is
  // skipped, and the ids are sorted and made unique. With no store, or no
  // section: Grid, no plugin chosen, and none hidden.
  static PanelChoice read(const kvstorage::Store* i_store,
                          std::string_view i_section = SECTION);

  // Keeps the choice in the section. An empty chosen id, or no hidden ids,
  // removes the key.
  static void write(kvstorage::Store& o_store, const PanelChoice& i_choice,
                    std::string_view i_section = SECTION);

  // Whether the panel is open. With no store, no key, or a key that is not a
  // bool: closed.
  static bool readOpen(const kvstorage::Store* i_store,
                       std::string_view i_section = SECTION);

  // Keeps whether the panel is open in the section.
  static void writeOpen(kvstorage::Store& o_store, bool i_open,
                        std::string_view i_section = SECTION);
};

}  // namespace iv::plugin
