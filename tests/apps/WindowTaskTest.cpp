#include <catch2/catch_test_macros.hpp>
#include <functional>
#include <stdexcept>
#include <vector>

#include "WindowTask.h"

namespace iv::apps {

TEST_CASE("A window task hands what its work made to the window") {
  std::vector<std::function<void()>> posted;
  int seen = 0;
  WindowTask task([&seen] { return [&seen] { seen = 7; }; },
                  [&posted](std::function<void()> i_answer) {
                    posted.push_back(std::move(i_answer));
                  });
  task.run();
  // The work ran on the pool, and its answer waits for the window's thread.
  REQUIRE(posted.size() == 1U);
  CHECK(seen == 0);
  posted.front()();
  CHECK(seen == 7);
}

TEST_CASE("A window task whose work throws gives no answer, and goes on") {
  std::size_t posted = 0U;
  WindowTask task(
      []() -> WindowTask::Answer { throw std::runtime_error("broken"); },
      [&posted](const std::function<void()>&) { ++posted; });
  task.run();
  CHECK(posted == 0U);
}

}  // namespace iv::apps
