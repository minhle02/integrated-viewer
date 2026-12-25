#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <thread>

#include "iv/base/Clock.h"
#include "iv/base/CondVarWaiter.h"

namespace iv::base {
namespace {

using std::chrono::milliseconds;

TEST_CASE("CondVarWaiter returns at once after a wake that nobody waited for") {
  CondVarWaiter waiter;
  waiter.wake();
  waiter.wake();

  const Clock::time_point before = Clock::now();
  waiter.wait(before + std::chrono::hours(1));

  CHECK(Clock::now() - before < std::chrono::minutes(1));
}

TEST_CASE("CondVarWaiter returns at its deadline") {
  CondVarWaiter waiter;
  const Clock::time_point deadline = Clock::now() + milliseconds(10);

  waiter.wait(deadline);

  CHECK(Clock::now() >= deadline);
}

TEST_CASE("CondVarWaiter wakes a wait from another thread") {
  CondVarWaiter waiter;
  std::thread waking([&] {
    std::this_thread::sleep_for(milliseconds(10));
    waiter.wake();
  });

  waiter.wait(std::nullopt);  // returns only after the wake

  waking.join();
  SUCCEED();
}

}  // namespace
}  // namespace iv::base
