#include "WindowTask.h"

#include <cstdio>
#include <utility>

namespace iv::apps {

WindowTask::WindowTask(Work i_work, Post i_post)
    : m_work(std::move(i_work)), m_post(std::move(i_post)) {}

ports::TaskPriority WindowTask::priority() const {
  // Someone is looking at the window, which waits for the answer.
  return ports::TASK_PRIORITY_HIGH;
}

void WindowTask::run() noexcept {
  try {
    m_post(m_work());
  } catch (...) {
    // The work reports what goes wrong with an error in its answer. Anything
    // else is dropped: the answer is not given.
    std::fputs("iv: a window task gave no answer\n", stderr);
  }
}

}  // namespace iv::apps
