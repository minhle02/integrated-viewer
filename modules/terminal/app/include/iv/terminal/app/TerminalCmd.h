#pragma once

#include <cstdint>
#include <string>
#include <variant>
#include <vector>

#include "iv/ports/ShellLink.h"
#include "iv/terminal/api/ShellRequest.h"
#include "iv/terminal/core/QuickCommands.h"

namespace iv::terminal {

// What the app asks of the world, as data.
struct StartShell {
  ShellRequest request;
  // The text of the shell before stays on the screen, as after a restart of
  // adbd.
  bool keepScreen = false;
};
struct StopShell {};
struct WriteShell {
  std::string bytes;
};
struct ResizeShell {
  uint16_t cols = 80U;
  uint16_t rows = 24U;
};
struct RestartAdbd {
  std::string serial;
  ports::AdbdUser user = ports::ADBD_USER_ROOT;
  uint64_t ticket = 0U;
};
// A line in the screen, from the app and not the shell.
struct Note {
  uint64_t ticket = 0U;
  std::string text;
  bool error = false;
};
// The groups and the open tabs, to keep.
struct SaveQuick {
  std::vector<QuickGroup> groups;
  std::vector<uint32_t> open;
};
// Try again to reach the devices.
struct RetryDevices {};

using TerminalCmd = std::variant<StartShell, StopShell, WriteShell, ResizeShell,
                                 RestartAdbd, Note, SaveQuick, RetryDevices>;

}  // namespace iv::terminal
