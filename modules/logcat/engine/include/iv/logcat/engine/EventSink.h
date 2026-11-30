#pragma once

#include "iv/logcat/engine/Event.h"

namespace iv::logcat {

// Where the engine's events go.
class EventSink {
 public:
  virtual ~EventSink() = default;
  virtual void publish(Event i_event) = 0;
};

}  // namespace iv::logcat
