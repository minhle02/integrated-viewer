#pragma once

#include <vector>

#include "iv/scrcpy/api/MirrorEvent.h"

namespace iv::scrcpy {

// Where the answers of the plugins' commands wait for the panel: the effects
// put them in, and the plugin device gives them out. For one thread, the one of
// the app's loop.
class ExecInbox {
 public:
  void push(ShellDone i_done);
  // Everything that waits, oldest first.
  std::vector<ShellDone> take();

 private:
  std::vector<ShellDone> m_waiting;
};

}  // namespace iv::scrcpy
