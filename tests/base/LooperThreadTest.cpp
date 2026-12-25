#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <latch>
#include <thread>
#include <vector>

#include "RecordingHandler.h"
#include "iv/base/Looper.h"
#include "iv/base/LooperThread.h"

namespace iv::base {
namespace {

TEST_CASE("LooperThread handles messages in order on its own thread") {
  Looper<uint32_t> looper;
  std::vector<uint32_t> handled;  // written by the looper's thread
  std::thread::id handlerThread;
  std::latch done(3);
  RecordingHandler handler([&](const uint32_t i_number) {
    handled.push_back(i_number);
    handlerThread = std::this_thread::get_id();
    done.count_down();
  });
  looper.post(1U);
  LooperThread<uint32_t> thread(looper, handler);

  thread.start();
  looper.post(2U);
  looper.post(3U);
  done.wait();
  thread.shutdown();
  thread.shutdown();

  CHECK(handled == std::vector<uint32_t>{1U, 2U, 3U});
  CHECK(handlerThread != std::this_thread::get_id());
}

TEST_CASE("LooperThread can be shut down or destroyed in any state") {
  Looper<uint32_t> neverStartedLooper;
  Looper<uint32_t> sleepingLooper;
  std::latch handled(1);
  RecordingHandler handler([&](uint32_t) { handled.count_down(); });
  LooperThread<uint32_t> neverStarted(neverStartedLooper, handler);
  neverStarted.shutdown();

  {
    LooperThread<uint32_t> sleeping(sleepingLooper, handler);
    sleeping.start();
    sleepingLooper.post(1U);
    handled.wait();
  }  // the destructor quits and joins

  CHECK_FALSE(sleepingLooper.loopOnce(handler));
}

}  // namespace
}  // namespace iv::base
