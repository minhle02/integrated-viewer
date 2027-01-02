#pragma once

#include <cstdint>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

enum TreeRowKind : uint8_t {
  TREE_ROW_KIND_FILE = 0,
  TREE_ROW_KIND_FOLDER,
};

struct TreeRowSpec {
  const char* id = "node";
  std::string_view label = {};
  TreeRowKind kind = TREE_ROW_KIND_FILE;
  // How many folders it is inside of: the row is indented by it.
  uint32_t depth = 0U;
  // Of a folder: whether its children are shown. Its arrow points to it.
  bool expanded = false;
  bool checked = false;
  // A few words at the right end, such as a file's size.
  std::string_view note = {};
  bool selected = false;
  // Drawn faint, as a file that is open already. Its checkbox is gone.
  bool disabled = false;
  // Buttons at the right end, before the note: open all that is in it, list it
  // again, close it, and delete it.
  bool openable = false;
  bool refreshable = false;
  bool closable = false;
  bool deletable = false;
};

struct TreeRowResult {
  bool clicked = false;
  // Double-clicked.
  bool opened = false;
  // The arrow of a folder was clicked.
  bool expandToggled = false;
  bool toggled = false;
  bool openPressed = false;
  bool refreshed = false;
  bool closed = false;
  bool deleted = false;
};

// A line of a tree in a panel: a folder or a file. It takes the width there
// is, and knows nothing of what the tree shows.
class TreeRow {
 public:
  static TreeRowResult draw(const TreeRowSpec& i_spec, const Look& i_look);
};

}  // namespace iv::ui
