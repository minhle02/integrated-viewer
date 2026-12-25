#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace iv::plugin {

// How the extension panel lays out the cards.
enum PanelMode : uint8_t {
  PANEL_MODE_GRID = 0,  // in columns, as many as the width holds
  PANEL_MODE_SINGLE,    // one card, chosen in a drop-down
  PANEL_MODE_MAX,
};

// What the user chose in the panel, as the app keeps it.
struct PanelChoice {
  PanelMode mode = PANEL_MODE_GRID;
  // The id of the plugin that Single shows. Empty: none was chosen.
  std::string chosen;
  // The ids of the plugins that Grid does not show, sorted, each once. Empty:
  // Grid shows all. An id may name a plugin that is not there now.
  std::vector<std::string> hidden;

  bool operator==(const PanelChoice&) const = default;
};

}  // namespace iv::plugin
