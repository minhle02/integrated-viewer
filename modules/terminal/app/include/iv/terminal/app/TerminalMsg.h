#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/ports/DeviceService.h"
#include "iv/terminal/api/ShellEvent.h"
#include "iv/terminal/core/QuickCommands.h"
#include "iv/ui/UserColor.h"

namespace iv::terminal {

// From the view.
struct DeviceChosen {
  std::string serial;
};
struct StartPressed {};
struct StopPressed {};
// Try again to reach the devices.
struct RetryPressed {};
struct RootPressed {};
struct UnrootPressed {};
// Bytes for the shell, already encoded by the emulator.
struct Typed {
  std::string bytes;
};
struct ScreenSized {
  uint16_t cols = 80U;
  uint16_t rows = 24U;
};
struct QuickPressed {
  uint32_t group = 0U;
  uint32_t command = 0U;
};
struct TabToggled {
  uint32_t group = 0U;
};
struct GroupAdded {
  std::string name;
  ui::UserColor color;
};
struct GroupChanged {
  uint32_t group = 0U;
  std::string name;
  ui::UserColor color;
};
struct GroupRemoved {
  uint32_t group = 0U;
};
// A group that comes from a configuration file, with no IDs yet.
struct NewGroup {
  std::string name;
  std::optional<ui::UserColor> color;  // none: a free one, or as it was
  std::vector<QuickCommand> commands;
};
// Groups of an import: added at the end.
struct GroupsImported {
  std::vector<NewGroup> groups;
};
// The groups that a plugin applies. A group replaces the one with its name.
// With replaceAll, a group that is not here goes, and the groups take this
// order.
struct GroupsPut {
  std::vector<NewGroup> groups;
  bool replaceAll = false;
};
struct CommandAdded {
  uint32_t group = 0U;
  std::string label;
  std::string command;
};
struct CommandChanged {
  uint32_t group = 0U;
  uint32_t command = 0U;
  std::string label;
  std::string text;
};
struct CommandRemoved {
  uint32_t group = 0U;
  uint32_t command = 0U;
};

// From the sources.
struct DevicesChanged {
  ports::DeviceSnapshot snapshot;
};
struct FromShell {
  ShellEvent event;
};

using TerminalMsg =
    std::variant<DeviceChosen, StartPressed, StopPressed, RetryPressed,
                 RootPressed, UnrootPressed, Typed, ScreenSized, QuickPressed,
                 TabToggled, GroupAdded, GroupChanged, GroupRemoved,
                 GroupsImported, GroupsPut, CommandAdded, CommandChanged,
                 CommandRemoved, DevicesChanged, FromShell>;

}  // namespace iv::terminal
