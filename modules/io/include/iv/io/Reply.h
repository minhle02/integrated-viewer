#pragma once

#include <memory>
#include <utility>

namespace iv::io {

// Where the results for a feature go.
template <class Msg>
class ReplyTarget {
 public:
  virtual ~ReplyTarget() = default;
  // Any thread.
  virtual void post(Msg i_msg) = 0;
};

// What a feature's state keeps to get results back, and gives to its tasks. A
// task posts its one result through it, from any thread. When the loop is
// gone, the result is dropped, and what it carries is freed on the task's
// thread. A Reply made with no target drops everything.
template <class Msg>
class Reply {
 public:
  Reply() = default;
  explicit Reply(std::shared_ptr<ReplyTarget<Msg>> i_target)
      : m_target(std::move(i_target)) {}

  void post(Msg i_msg) const {
    if (m_target) {
      m_target->post(std::move(i_msg));
    }
  }

 private:
  std::shared_ptr<ReplyTarget<Msg>> m_target;
};

}  // namespace iv::io
