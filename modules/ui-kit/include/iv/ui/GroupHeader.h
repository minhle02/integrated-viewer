#pragma once

#include <optional>
#include <string>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct GroupHeaderSpec {
  const char* id = "group";
  std::string_view label = {};
  // Whether its rows are shown. The arrow points to them.
  bool open = true;
  // The switch of the group. A group that is off has a dim label.
  bool on = true;
  // A few words before the buttons, such as a count.
  std::string_view note = {};
  // A text field takes the place of the label, with renameValue.
  bool renaming = false;
  std::string_view renameValue = {};
  // Gives the keyboard to the field. Set it for one frame.
  bool renameFocus = false;
};

struct GroupHeaderResult {
  // The arrow or the label was clicked.
  bool openToggled = false;
  bool switched = false;
  // The button that adds a row.
  bool added = false;
  // The button that opens the menu of the group.
  bool menuAsked = false;
  // The text of the field, if it is not renameValue.
  std::optional<std::string> renamed;
  // The field lost the keyboard: the new name stands.
  bool renameDone = false;
};

// The header of a group of rows in a panel: an arrow that opens it, a switch,
// its name, and buttons to add a row and to open its menu. It takes the width
// there is.
class GroupHeader {
 public:
  static GroupHeaderResult draw(const GroupHeaderSpec& i_spec,
                                const Look& i_look);
};

}  // namespace iv::ui
