#pragma once

#include "iv/logcat/engine/EventSink.h"

namespace iv::logcat {

// Drops every event, for a load that nobody is waiting for any more.
class NullEventSink final : public EventSink {
 public:
  void publish(Event /*i_event*/) override {}
};

}  // namespace iv::logcat
