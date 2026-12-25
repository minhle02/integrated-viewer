#include <catch2/catch_test_macros.hpp>
#include <chrono>
#include <cstdint>
#include <latch>
#include <thread>
#include <vector>

#include "RecordingHandler.h"
#include "iv/base/Clock.h"
#include "iv/base/Looper.h"
#include "iv/base/TimerKey.h"
#include "iv/base/Waiter.h"

namespace iv::base {
namespace {

using std::chrono::milliseconds;

// A waiter that sleeps nowhere: it records the deadlines it was given.
class RecordingWaiter final : public Waiter {
 public:
  void wait(const std::optional<Clock::time_point> i_deadline) override {
    deadlines.push_back(i_deadline);
  }
  void wake() override { ++wakes; }

  std::vector<std::optional<Clock::time_point>> deadlines;
  uint32_t wakes = 0U;
};

TEST_CASE("Looper gives one waiting message per loopOnce, in order") {
  Looper<uint32_t> looper;
  std::vector<uint32_t> handled;
  RecordingHandler handler(
      [&](const uint32_t i_number) { handled.push_back(i_number); });
  CHECK_FALSE(looper.loopOnce(handler));

  looper.post(1U);
  looper.post(2U);

  CHECK(looper.loopOnce(handler));
  CHECK(handled == std::vector<uint32_t>{1U});
  CHECK(looper.loopOnce(handler));
  CHECK(handled == std::vector<uint32_t>{1U, 2U});
  CHECK_FALSE(looper.loopOnce(handler));
}

TEST_CASE("Looper handles a message posted by the handler after the others") {
  Looper<uint32_t> looper;
  std::vector<uint32_t> handled;
  RecordingHandler handler([&](const uint32_t i_number) {
    handled.push_back(i_number);
    if (i_number == 1U) {
      looper.post(3U);
    }
  });
  looper.post(1U);
  looper.post(2U);

  while (looper.loopOnce(handler)) {
  }

  CHECK(handled == std::vector<uint32_t>{1U, 2U, 3U});
}

TEST_CASE("Looper stops after the message that quits, dropping the rest") {
  Looper<uint32_t> looper;
  std::vector<uint32_t> handled;
  RecordingHandler handler([&](const uint32_t i_number) {
    handled.push_back(i_number);
    looper.quit();
  });
  looper.post(1U);
  looper.post(2U);
  looper.startTimer(TimerKey{1U, 1U}, milliseconds(0), 4U);

  looper.loop(handler);
  looper.post(3U);
  looper.startTimer(TimerKey{1U, 2U}, milliseconds(0), 5U);

  CHECK(handled == std::vector<uint32_t>{4U});
  CHECK_FALSE(looper.loopOnce(handler));
  CHECK_FALSE(looper.nextDue());
}

TEST_CASE("Looper does not loop after quit") {
  Looper<uint32_t> looper;
  uint32_t handledCount = 0U;
  RecordingHandler handler([&](uint32_t) { ++handledCount; });
  looper.post(1U);
  looper.quit();
  looper.quit();

  looper.loop(handler);

  CHECK(handledCount == 0U);
}

TEST_CASE("Looper wakes a sleeping loop to quit") {
  Looper<uint32_t> looper;
  std::latch handled(1);
  RecordingHandler handler([&](uint32_t) { handled.count_down(); });
  std::thread thread([&] { looper.loop(handler); });
  looper.post(1U);
  handled.wait();  // the loop is running, and has nothing left to do

  looper.quit();
  thread.join();

  SUCCEED();
}

TEST_CASE("Looper fires a timer that is due before the waiting messages") {
  Looper<uint32_t> looper;
  std::vector<uint32_t> handled;
  RecordingHandler handler(
      [&](const uint32_t i_number) { handled.push_back(i_number); });
  looper.post(1U);
  looper.startTimer(TimerKey{1U, 1U}, milliseconds(0), 10U);
  looper.startTimer(TimerKey{1U, 2U}, milliseconds(0), 11U);
  looper.startTimer(TimerKey{1U, 3U}, std::chrono::hours(1), 12U);

  while (looper.loopOnce(handler)) {
  }

  // The timers that are due fire in the order they were started. The one that
  // is not due waits.
  CHECK(handled == std::vector<uint32_t>{10U, 11U, 1U});
  CHECK(looper.nextDue());
}

TEST_CASE("Looper fires timers in the order they are due") {
  Looper<uint32_t> looper;
  std::vector<uint32_t> handled;
  RecordingHandler handler([&](const uint32_t i_number) {
    handled.push_back(i_number);
    if (handled.size() == 2U) {
      looper.quit();
    }
  });
  looper.startTimer(TimerKey{1U, 1U}, milliseconds(40), 20U);
  looper.startTimer(TimerKey{1U, 2U}, milliseconds(10), 21U);

  looper.loop(handler);  // sleeps until each one is due

  CHECK(handled == std::vector<uint32_t>{21U, 20U});
}

TEST_CASE("Looper replaces a timer with the same key, and cancels one") {
  Looper<uint32_t> looper;
  std::vector<uint32_t> handled;
  RecordingHandler handler(
      [&](const uint32_t i_number) { handled.push_back(i_number); });
  looper.startTimer(TimerKey{1U, 1U}, milliseconds(0), 30U);
  looper.startTimer(TimerKey{1U, 1U}, milliseconds(0), 31U);  // replaces 30
  looper.startTimer(TimerKey{2U, 1U}, milliseconds(0), 32U);  // another owner
  looper.startTimer(TimerKey{1U, 2U}, milliseconds(0), 33U);
  looper.cancelTimer(TimerKey{1U, 2U});
  looper.cancelTimer(TimerKey{9U, 9U});  // no such timer

  while (looper.loopOnce(handler)) {
  }

  CHECK(handled == std::vector<uint32_t>{31U, 32U});
}

TEST_CASE("Looper wakes its waiter for a post and a timer") {
  RecordingWaiter waiter;
  Looper<uint32_t> looper(waiter);
  RecordingHandler handler([](uint32_t) {});
  looper.post(1U);
  CHECK(waiter.wakes == 1U);
  const Clock::time_point before = Clock::now();
  looper.startTimer(TimerKey{1U, 1U}, std::chrono::hours(1), 2U);
  CHECK(waiter.wakes == 2U);

  CHECK(looper.loopOnce(handler));        // the message
  CHECK_FALSE(looper.loopOnce(handler));  // the timer is not due
  CHECK(looper.nextDue() >= before + std::chrono::hours(1));

  looper.cancelTimer(TimerKey{1U, 1U});
  CHECK_FALSE(looper.nextDue());
}

TEST_CASE("Looper gives its loop the deadline of the next timer") {
  RecordingWaiter waiter;
  Looper<uint32_t> looper(waiter);
  RecordingHandler handler([&](uint32_t) { looper.quit(); });
  looper.startTimer(TimerKey{1U, 1U}, milliseconds(1), 1U);
  looper.startTimer(TimerKey{1U, 2U}, std::chrono::hours(1), 2U);
  const std::optional<Clock::time_point> due = looper.nextDue();

  looper.loop(handler);  // the waiter does not sleep, so it spins to the timer

  REQUIRE_FALSE(waiter.deadlines.empty());
  CHECK(waiter.deadlines.front() == due);
}

TEST_CASE("Looper wakes a sleeping loop for a message from another thread") {
  Looper<uint32_t> looper;
  std::vector<uint32_t> handled;  // written by the loop's thread
  RecordingHandler handler([&](const uint32_t i_number) {
    handled.push_back(i_number);
    if (i_number == 3U) {
      looper.quit();
    }
  });
  std::thread thread([&] { looper.loop(handler); });

  looper.post(1U);
  looper.startTimer(TimerKey{1U, 1U}, milliseconds(5), 2U);
  std::this_thread::sleep_for(milliseconds(20));
  looper.post(3U);
  thread.join();

  CHECK(handled == std::vector<uint32_t>{1U, 2U, 3U});
}

}  // namespace
}  // namespace iv::base
