#pragma once

#include <functional>

#include "iv/ports/Executor.h"

namespace iv::apps {

// Work for a pool whose answer belongs to the window's thread. The work makes
// the answer, as a function, and the task hands it to the window, which runs it
// during a later frame. Use it for what waits for the disk or the browser, so
// that the window does not.
class WindowTask final : public ports::Task {
 public:
  // What the work makes.
  using Answer = std::function<void()>;
  using Work = std::function<Answer()>;
  // Window::poster(): it may be called from any thread.
  using Post = std::function<void(Answer)>;

  WindowTask(Work i_work, Post i_post);

  ports::TaskPriority priority() const override;
  void run() noexcept override;

 private:
  Work m_work;
  Post m_post;
};

}  // namespace iv::apps
