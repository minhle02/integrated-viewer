#pragma once

#include <emscripten/proxying.h>
#include <pthread.h>

#include <expected>
#include <functional>

#include "iv/base/Error.h"

namespace iv::platform {

// A call to JavaScript on another thread, which may answer later. The caller
// sleeps until it does. Web only.
class BrowserCall {
 public:
  // Where JavaScript puts the answer: pass the three on to ivSucceed or ivFail
  // of BrowserCall.js.
  struct Answer {
    em_proxying_ctx* context = nullptr;
    double* value = nullptr;
    char* error = nullptr;  // ERROR_SIZE bytes
  };
  using Start = std::function<void(const Answer&)>;

  static constexpr size_t ERROR_SIZE = 256U;

  // Runs i_start on i_target, which must not be this thread, and returns the
  // value it answers with, or why it failed.
  static std::expected<double, base::Error> make(
      emscripten::ProxyingQueue& o_queue, const pthread_t i_target,
      const Start& i_start);
};

}  // namespace iv::platform
