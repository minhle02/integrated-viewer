#include <catch2/catch_test_macros.hpp>
#include <cstdint>
#include <latch>
#include <thread>
#include <vector>

#include "FunctionHandler.h"
#include "iv/logcat/engine/Looper.h"

namespace iv::logcat {
namespace {

TEST_CASE("Looper gives one waiting message per loopOnce, in order") {
  Looper looper;
  std::vector<uint32_t> handled;
  FunctionHandler handler([&](const Request& i_request) {
    handled.push_back(FunctionHandler::numberOf(i_request));
  });
  CHECK_FALSE(looper.loopOnce(handler));

  looper.post(FunctionHandler::numbered(1U));
  looper.post(FunctionHandler::numbered(2U));

  CHECK(looper.loopOnce(handler));
  CHECK(handled == std::vector<uint32_t>{1U});
  CHECK(looper.loopOnce(handler));
  CHECK(handled == std::vector<uint32_t>{1U, 2U});
  CHECK_FALSE(looper.loopOnce(handler));
}

TEST_CASE("Looper handles a message posted by the handler after the others") {
  Looper looper;
  std::vector<uint32_t> handled;
  FunctionHandler handler([&](const Request& i_request) {
    const uint32_t number = FunctionHandler::numberOf(i_request);
    handled.push_back(number);
    if (number == 1U) {
      looper.post(FunctionHandler::numbered(3U));
    }
  });
  looper.post(FunctionHandler::numbered(1U));
  looper.post(FunctionHandler::numbered(2U));

  while (looper.loopOnce(handler)) {
  }

  CHECK(handled == std::vector<uint32_t>{1U, 2U, 3U});
}

TEST_CASE("Looper stops after the message that quits, dropping the rest") {
  Looper looper;
  std::vector<uint32_t> handled;
  FunctionHandler handler([&](const Request& i_request) {
    handled.push_back(FunctionHandler::numberOf(i_request));
    looper.quit();
  });
  looper.post(FunctionHandler::numbered(1U));
  looper.post(FunctionHandler::numbered(2U));

  looper.loop(handler);
  looper.post(FunctionHandler::numbered(3U));

  CHECK(handled == std::vector<uint32_t>{1U});
  CHECK_FALSE(looper.loopOnce(handler));
}

TEST_CASE("Looper does not loop after quit") {
  Looper looper;
  uint32_t handledCount = 0U;
  FunctionHandler handler([&](const Request&) { ++handledCount; });
  looper.post(FunctionHandler::numbered(1U));
  looper.quit();
  looper.quit();

  looper.loop(handler);

  CHECK(handledCount == 0U);
}

TEST_CASE("Looper wakes a sleeping loop to quit") {
  Looper looper;
  std::latch handled(1);
  FunctionHandler handler([&](const Request&) { handled.count_down(); });
  std::thread thread([&] { looper.loop(handler); });
  looper.post(FunctionHandler::numbered(1U));
  handled.wait();  // the loop is running, and has nothing left to do

  looper.quit();
  thread.join();

  SUCCEED();
}

}  // namespace
}  // namespace iv::logcat
