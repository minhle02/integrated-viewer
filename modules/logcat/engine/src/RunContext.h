#pragma once

#include <cstdint>
#include <memory>

#include "GatedEventSink.h"
#include "LayerSet.h"
#include "Looper.h"

namespace iv::logcat {

// What the parts of one run share. The run owns it, and outlives them.
struct RunContext {
  uint64_t number = 0U;  // of the run
  std::shared_ptr<Looper> looper;
  std::shared_ptr<const LayerSet> layers;  // the newest
  GatedEventSink events;
};

}  // namespace iv::logcat
