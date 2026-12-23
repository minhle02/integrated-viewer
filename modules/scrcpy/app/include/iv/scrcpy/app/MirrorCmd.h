#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <variant>

#include "iv/scrcpy/api/MirrorEvent.h"
#include "iv/scrcpy/api/MirrorRequest.h"
#include "iv/scrcpy/core/ControlMessage.h"

namespace iv::scrcpy {

// What the app asks of the world, as data.
struct StartMirror {
  MirrorRequest request;
};
struct StopMirror {};
struct SendControl {
  ControlMessage message;
};
struct ListDisplays {
  std::string serial;
  uint64_t ticket = 0U;
};
// A shell command on a device, apart from the mirror.
struct RunShell {
  std::string serial;
  std::string command;
};
// A shell command on a device whose output is wanted. Its answer is a
// ShellDone of the ticket.
struct RunExec {
  std::string serial;
  std::string command;
  uint64_t ticket = 0U;
  std::chrono::milliseconds time{500};
};
// Gives the answer of a command to the plugins.
struct ReportExec {
  ShellDone done;
};
// Try again to reach the devices.
struct RetryDevices {};

using MirrorCmd =
    std::variant<StartMirror, StopMirror, SendControl, ListDisplays, RunShell,
                 RunExec, ReportExec, RetryDevices>;

}  // namespace iv::scrcpy
