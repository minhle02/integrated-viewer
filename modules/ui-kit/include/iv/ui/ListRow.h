#pragma once

#include <optional>
#include <string_view>

#include "iv/ui/Look.h"
#include "iv/ui/UserColor.h"

namespace iv::ui {

struct ListRowSpec {
  const char* id = "row";
  std::string_view label = {};
  // A checkbox, if there is one. A row switched off is drawn dim.
  std::optional<bool> checked = {};
  // A character before the label that says what kind of row it is.
  std::string_view sign = {};
  // A square of this color, if any.
  std::optional<MarkColor> mark = {};
  // The label in a user color, or highlighted in one, as a filter's lines.
  std::optional<UserLook> look = {};
  // A few words before the label, in the log's font, such as a line number.
  std::string_view prefix = {};
  // A few words at the right end, such as how a file is doing.
  std::string_view note = {};
  // The note says something has gone wrong.
  bool noteWrong = false;
  bool selected = false;
  // The label is in the log's font, as text from a log is.
  bool monospace = false;
  // Drawn faint, and the row cannot be clicked. Its buttons still work.
  bool disabled = false;
  // Drawn dim, and it still works, such as a row of a group that is off.
  bool dim = false;
  // Room before the row's content, for a row inside a group.
  float indent = 0.0F;
  bool removable = false;
  // A button that asks to edit it.
  bool editable = false;
  // Buttons that move it up and down, as for the order of files.
  bool movable = false;
};

struct ListRowResult {
  bool clicked = false;
  // Double-clicked, as to edit it.
  bool opened = false;
  bool toggled = false;
  bool removed = false;
  bool edited = false;
  bool movedUp = false;
  bool movedDown = false;
};

// A line of a list in a panel: a filter, a file, a bookmark. It takes the
// width there is.
class ListRow {
 public:
  static ListRowResult draw(const ListRowSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
