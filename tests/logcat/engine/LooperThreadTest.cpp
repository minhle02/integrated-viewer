#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <latch>
#include <thread>
#include <vector>

#include "FunctionHandler.h"
#include "iv/logcat/engine/LooperThread.h"

namespace iv::logcat {
namespace {

TEST_CASE("LooperThread handles messages in order on its own thread") {
  Looper looper;
  std::vector<uint32_t> handled;  // written by the looper's thread
  std::thread::id handlerThread;
  std::latch done(3);
  FunctionHandler handler([&](const Request& i_request) {
    handled.push_back(FunctionHandler::numberOf(i_request));
    handlerThread = std::this_thread::get_id();
    done.count_down();
  });
  looper.post(FunctionHandler::numbered(1U));
  LooperThread thread(looper, handler);

  thread.start();
  looper.post(FunctionHandler::numbered(2U));
  looper.post(FunctionHandler::numbered(3U));
  done.wait();
  thread.shutdown();
  thread.shutdown();

  CHECK(handled == std::vector<uint32_t>{1U, 2U, 3U});
  CHECK(handlerThread != std::this_thread::get_id());
}

TEST_CASE("LooperThread can be shut down or destroyed in any state") {
  Looper neverStartedLooper;
  Looper sleepingLooper;
  std::latch handled(1);
  FunctionHandler handler([&](const Request&) { handled.count_down(); });
  LooperThread neverStarted(neverStartedLooper, handler);
  neverStarted.shutdown();

  {
    LooperThread sleeping(sleepingLooper, handler);
    sleeping.start();
    sleepingLooper.post(FunctionHandler::numbered(1U));
    handled.wait();
  }  // the destructor quits and joins

  CHECK_FALSE(sleepingLooper.loopOnce(handler));
}

}  // namespace
}  // namespace iv::logcat
