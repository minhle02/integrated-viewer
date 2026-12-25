#pragma once

#include <optional>

#include "iv/base/Clock.h"

namespace iv::base {

// How a looper sleeps while it has nothing to do.
class Waiter {
 public:
  virtual ~Waiter() = default;

  // Returns at the deadline, after wake(), or when the waiter has events of
  // its own, such as a reactor's. With no deadline, it can sleep forever. A
  // wake() that comes while nobody waits makes the next wait return at once.
  virtual void wait(std::optional<Clock::time_point> i_deadline) = 0;

  // Any thread may call it.
  virtual void wake() = 0;
};

}  // namespace iv::base
