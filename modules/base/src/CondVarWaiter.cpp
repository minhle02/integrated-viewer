#include "iv/base/CondVarWaiter.h"

namespace iv::base {

void CondVarWaiter::wait(const std::optional<Clock::time_point> i_deadline) {
  std::unique_lock lock(m_mutex);
  if (i_deadline) {
    m_wake.wait_until(lock, *i_deadline, [this] { return m_woken; });
  } else {
    m_wake.wait(lock, [this] { return m_woken; });
  }
  m_woken = false;
}

void CondVarWaiter::wake() {
  {
    const std::lock_guard lock(m_mutex);
    m_woken = true;
  }
  m_wake.notify_one();
}

}  // namespace iv::base
