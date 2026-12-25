#pragma once

#include <emscripten/proxying.h>
#include <emscripten/threading.h>

#include <catch2/catch_test_macros.hpp>
#include <functional>

namespace iv::platform {

// Runs i_work on the main thread, and waits for it to end. For a test, which
// runs on a worker.
inline void onMain(const std::function<void()>& i_work) {
  static emscripten::ProxyingQueue queue;
  REQUIRE(queue.proxySync(emscripten_main_runtime_thread_id(), i_work));
}

}  // namespace iv::platform
