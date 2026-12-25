#pragma once

#include <cstddef>
#include <optional>
#include <span>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct DropdownOption {
  std::string_view label;
  // Shown at the right, such as why it cannot be chosen.
  std::string_view note = {};
  // A small tag at the right, such as the kind of a screen. With a note, the
  // note goes left of it.
  std::string_view chip = {};
  // The chip stands out. Otherwise it is dimmed.
  bool chipStrong = false;
  bool disabled = false;
  // A line above it starts a new group. The first option has no line.
  bool groupStart = false;
  // The label is in italic, such as a choice that is not one of the others.
  bool italic = false;
  // A check box before the label, as Checkbox draws it. None: no box. An
  // option that is not checked has a dim label.
  std::optional<bool> checked = {};
};

struct DropdownSpec {
  const char* id = "dropdown";
  // On the button: an icon, a prefix in a dim color, such as "Device:", and
  // what is chosen or what there is to do.
  std::string_view icon = {};
  std::string_view prefix = {};
  std::string_view label = {};
  std::span<const DropdownOption> options = {};
  std::optional<size_t> chosen = {};  // marked in the list
  // Said in the list when there are no options.
  std::string_view empty = {};
  float width = 160.0F;
  float listWidth = 300.0F;
  bool monospace = false;  // the options are in the log's font
  bool wrong = false;      // the button says that something has gone wrong
  bool disabled = false;
  // A click on an option does not close the list, as for options with check
  // boxes. draw still gives the option that was clicked.
  bool staysOpen = false;
};

// A button that shows one of several, and lists them under it when pressed. A
// click outside the list or Escape closes it. Call it every frame from the same
// place.
class Dropdown {
 public:
  // The option clicked, which closes the list unless the spec says that it
  // stays open.
  static std::optional<size_t> draw(const DropdownSpec& i_spec,
                                    const Look& i_look);
};

}  // namespace iv::ui
