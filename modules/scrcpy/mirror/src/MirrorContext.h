#pragma once

#include <cstddef>
#include <functional>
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
  // Asks the app for a frame, with no event. Any thread may call it.
  std::function<void()> wake;
};

}  // namespace iv::scrcpy
