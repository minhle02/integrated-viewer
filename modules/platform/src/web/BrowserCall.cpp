#include "BrowserCall.h"

#include <emscripten/em_macros.h>

#include <array>
#include <cassert>

extern "C" {

// Called by BrowserCall.js, on the thread the call was run on.
EMSCRIPTEN_KEEPALIVE void ivWebCallDone(em_proxying_ctx* const i_context,
                                        double* const o_value,
                                        const double i_value) {
  *o_value = i_value;
  emscripten_proxy_finish(i_context);
}

}  // extern "C"

namespace iv::platform {

std::expected<double, base::Error> BrowserCall::make(
    emscripten::ProxyingQueue& o_queue, const pthread_t i_target,
    const Start& i_start) {
  // On that thread it would wait for itself.
  assert(pthread_equal(pthread_self(), i_target) == 0);
  double value = 0.0;
  std::array<char, ERROR_SIZE> error{};  // stays empty if all is well
  const bool asked = o_queue.proxySyncWithCtx(
      i_target, [&i_start, &value, &error](
                    const emscripten::ProxyingQueue::ProxyingCtx i_context) {
        i_start(Answer{i_context.ctx, &value, error.data()});
      });
  if (!asked) {
    return std::unexpected(
        base::Error{base::ERROR_CODE_IO, "the browser did not answer"});
  }
  if (error.front() != '\0') {
    return std::unexpected(base::Error{base::ERROR_CODE_IO, error.data()});
  }
  return value;
}

}  // namespace iv::platform
