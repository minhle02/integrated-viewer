#pragma once

#include <condition_variable>
#include <mutex>
#include <optional>

#include "iv/base/Clock.h"
#include "iv/base/Waiter.h"

namespace iv::base {

// A waiter that sleeps on a condition variable. It has no events of its own.
class CondVarWaiter final : public Waiter {
 public:
  CondVarWaiter() = default;
  CondVarWaiter(const CondVarWaiter&) = delete;
  CondVarWaiter& operator=(const CondVarWaiter&) = delete;

  void wait(std::optional<Clock::time_point> i_deadline) override;
  void wake() override;

 private:
  std::mutex m_mutex;
  std::condition_variable m_wake;
  bool m_woken = false;  // a wake() that no wait has seen yet
};

}  // namespace iv::base
