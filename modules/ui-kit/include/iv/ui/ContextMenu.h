#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct MenuItem {
  std::string_view label;
  // The keys that do the same, shown at the right.
  std::string_view shortcut = {};
  // Drawn faint, and cannot be chosen.
  bool disabled = false;
  // A line is drawn above it, which starts a group.
  bool separated = false;
  // A sub-menu, which opens beside the item while the mouse is on the item. An
  // item with one is not chosen itself. The items of a sub-menu have no
  // sub-menu of their own.
  std::span<const MenuItem> items = {};
};

struct ContextMenuSpec {
  const char* id = "menu";
  // Opens it, at the mouse. Give this for one frame.
  bool open = false;
  // Asked for in every frame while it is open. With none, it closes.
  std::span<const MenuItem> items;
};

struct ContextMenuResult {
  // The item chosen, which closes the menu. For a choice in a sub-menu, the
  // item that has the sub-menu.
  std::optional<size_t> chosen;
  // For a choice in a sub-menu: the item chosen in it.
  std::optional<size_t> chosenInside;
  // The menu is on screen.
  bool visible = false;
};

// A menu at the mouse, as a right-click brings up. A click outside it or Escape
// closes it. It is as wide as its widest item, and 220 at least. Call it every
// frame from the same place.
class ContextMenu {
 public:
  static ContextMenuResult draw(const ContextMenuSpec& i_spec,
                                const Look& i_look);
};

}  // namespace iv::ui
