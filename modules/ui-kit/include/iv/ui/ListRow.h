#pragma once

#include <optional>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct ListRowSpec {
  const char* id = "row";
  std::string_view label = {};
  // A checkbox, if there is one. A row switched off is drawn dim.
  std::optional<bool> checked = {};
  // A square of this color, if any.
  std::optional<MarkColor> mark = {};
  bool selected = false;
  bool removable = false;
  // Buttons that move it up and down, as for the order of files.
  bool movable = false;
};

struct ListRowResult {
  bool clicked = false;
  // Double-clicked, as to edit it.
  bool opened = false;
  bool toggled = false;
  bool removed = false;
  bool movedUp = false;
  bool movedDown = false;
};

// A line of a list in a panel: a filter, a file, later a bookmark. It takes the
// width there is.
class ListRow {
 public:
  static ListRowResult draw(const ListRowSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
