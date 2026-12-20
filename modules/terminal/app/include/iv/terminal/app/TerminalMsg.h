#pragma once

#include <cstdint>
#include <string>
#include <variant>

#include "iv/ports/DeviceService.h"
#include "iv/terminal/api/ShellEvent.h"
#include "iv/ui/RowStyle.h"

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
  ui::MarkColor color = ui::MARK_COLOR_BLUE;
};
struct GroupChanged {
  uint32_t group = 0U;
  std::string name;
  ui::MarkColor color = ui::MARK_COLOR_BLUE;
};
struct GroupRemoved {
  uint32_t group = 0U;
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
                 CommandAdded, CommandChanged, CommandRemoved, DevicesChanged,
                 FromShell>;

}  // namespace iv::terminal
