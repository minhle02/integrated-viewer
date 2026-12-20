#pragma once

#include <cstddef>
#include <functional>
#include <string>
#include <vector>

#include "iv/ports/DeviceLink.h"
#include "iv/ports/VideoSink.h"
#include "iv/scrcpy/api/MirrorEvent.h"
#include "iv/scrcpy/mirror/MirrorTimes.h"

namespace iv::scrcpy {

// What the runs of a service use, all of it outliving them.
struct MirrorContext {
  ports::DeviceLink* link = nullptr;
  ports::VideoSink* sink = nullptr;  // none: no mirror can start
  const std::vector<std::byte>* server = nullptr;
  MirrorTimes times;
  // Tells an event to the service. Any thread may call it.
  std::function<void(MirrorEvent)> emit;
  // Whether the server file was copied to the device of that serial by this run
  // of the app, and has not been used since.
  std::function<bool(const std::string&)> isPushed;
  std::function<void(const std::string&)> setPushed;
};

}  // namespace iv::scrcpy
