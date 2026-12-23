#pragma once

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <variant>

#include "iv/base/ByteSource.h"
#include "iv/scrcpy/api/MirrorEvent.h"
#include "iv/scrcpy/api/MirrorPush.h"
#include "iv/scrcpy/api/MirrorRequest.h"
#include "iv/scrcpy/api/MirrorStream.h"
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
// Opens a stream of a plugin on the device.
struct OpenStream {
  std::string serial;
  std::shared_ptr<MirrorStream> stream;
  StreamTarget target;
};
// Ends a stream that cannot open: no mirror runs.
struct RefuseStream {
  std::shared_ptr<MirrorStream> stream;
};
// Copies a plugin's file to the device.
struct RunPush {
  std::string serial;
  std::shared_ptr<MirrorPush> push;
  std::shared_ptr<const base::ByteSource> data;
  std::string path;
  uint32_t mode = 0U;
};
// Ends a copy that cannot run: no mirror runs.
struct RefusePush {
  std::shared_ptr<MirrorPush> push;
};
// Ends each stream that is open, and each copy, as with no device: the mirror
// ends.
struct EndDeviceWork {};
// Try again to reach the devices.
struct RetryDevices {};

using MirrorCmd =
    std::variant<StartMirror, StopMirror, SendControl, ListDisplays, RunShell,
                 RunExec, ReportExec, OpenStream, RefuseStream, RunPush,
                 RefusePush, EndDeviceWork, RetryDevices>;

}  // namespace iv::scrcpy
