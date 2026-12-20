#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/ShellLink.h"
#include "iv/terminal/core/QuickCommands.h"

namespace iv::terminal {

// What the shell is doing. Idle: none was asked for yet, or the user stopped
// it.
struct ShellIdle {};
// The shell is being opened.
struct ShellStarting {};
struct ShellRunning {};
// The shell is over. Its text stays on the screen.
struct ShellEnded {
  std::optional<uint8_t> exitCode;   // it exited
  std::optional<base::Error> error;  // why, if it did not exit
};
using ShellPhase =
    std::variant<ShellIdle, ShellStarting, ShellRunning, ShellEnded>;

// A restart of the device's adb daemon that is under way.
struct AdbdRestart {
  ports::AdbdUser user = ports::ADBD_USER_ROOT;
  bool shellBefore = false;  // start a shell again when the device is back
};

struct TerminalState {
  std::vector<ports::Device> devices;
  std::optional<base::Error> devicesError;  // why they cannot be known
  std::optional<std::string> chosen;        // the serial of the device picked
  ShellPhase phase;
  std::optional<AdbdRestart> restarting;
  std::optional<bool> isRoot;  // from "id -u", once known
  uint16_t cols = 80U;
  uint16_t rows = 24U;
  std::vector<QuickGroup> groups;
  std::vector<uint32_t> openGroups;  // in the order they were opened
  uint32_t nextId = 1U;              // for new groups and commands
  uint64_t ticket = 0U;              // of the shell asked for last
  // Grows when the screen is to take the focus and show its bottom, as after a
  // click on a quick command.
  uint64_t focusRequest = 0U;
};

}  // namespace iv::terminal
