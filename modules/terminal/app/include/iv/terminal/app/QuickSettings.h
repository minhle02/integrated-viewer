#pragma once

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "iv/kvstorage/Store.h"
#include "iv/terminal/app/TerminalState.h"
#include "iv/terminal/core/QuickCommands.h"

namespace iv::terminal {

// The quick commands between runs, and where they are kept: the section
// terminal.quick. It is the only part of the app that knows the names of its
// keys and the shape of its records.
class QuickSettings {
 public:
  static constexpr int64_t VERSION = 2;
  static constexpr std::string_view SECTION = "terminal.quick";

  // The first state of the app: the default state, with the groups and the open
  // tabs that the store has. A command whose group is not there is dropped. A
  // group with a bad or missing id gets a new one, and a bad color is Blue.
  // An old mark name, which version 1 kept, reads as the user color in its
  // place.
  // With no store, the default state.
  static TerminalState read(const kvstorage::Store* const i_store);

  // Keeps the groups and the open tabs.
  static void write(kvstorage::Store& o_store,
                    const std::vector<QuickGroup>& i_groups,
                    const std::vector<uint32_t>& i_open);

  // The name of a user color in the file, such as "blue-lighter".
  static std::string colorName(const ui::UserColor i_color);
};

}  // namespace iv::terminal
