#pragma once

#include <optional>
#include <string_view>

#include "iv/kvstorage/DocumentCodec.h"
#include "iv/terminal/app/TerminalMsg.h"
#include "iv/terminal/core/QuickCommands.h"
#include "iv/ui/UserColor.h"

namespace iv::terminal {

// The record form of a group of quick commands, which the settings and the
// configuration file share.
class QuickRecords {
 public:
  // The fields "name" and "color", and a row for each command with the fields
  // "label" and "command".
  static kvstorage::Item itemOf(const QuickGroup& i_group);
  // The group of an item, with no IDs. A command with no label or no text is
  // left out.
  static NewGroup groupOf(const kvstorage::Item& i_item);
  // A user color by its name, or the one that takes the place of an old mark,
  // or none.
  static std::optional<ui::UserColor> colorOf(std::string_view i_name);
};

}  // namespace iv::terminal
