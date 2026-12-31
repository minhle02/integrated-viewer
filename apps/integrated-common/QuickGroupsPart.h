#pragma once

#include <functional>
#include <string_view>

#include "iv/config/app/ConfigCatalog.h"
#include "iv/terminal/app/TerminalMsg.h"
#include "iv/terminal/app/TerminalState.h"

namespace iv::apps {

// The quick commands of the terminal as a part of the configuration. It reads
// and changes the state of the terminal, which keeps the groups between runs.
class QuickGroupsPart {
 public:
  static constexpr std::string_view ID = "quick-groups";

  // i_read gives the state now. i_send takes the groups to add or to put.
  static config::ListPart make(
      const std::function<const terminal::TerminalState&()>& i_read,
      const std::function<void(terminal::TerminalMsg)>& i_send);
};

}  // namespace iv::apps
