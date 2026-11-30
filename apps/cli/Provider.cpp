#include "Provider.h"

#include <cstdint>
#include <utility>

#include "iv/logcat/engine/SessionSettings.h"
#include "iv/platform/StdFileSystem.h"
#include "iv/platform/ThreadPool.h"

namespace iv::cli {
namespace {

// One thread reads while the others parse.
constexpr uint32_t WORKER_COUNT = 4U;

}  // namespace

std::unique_ptr<ports::FileSystem> Provider<ports::FileSystem>::create() {
  return std::make_unique<platform::StdFileSystem>();
}

std::unique_ptr<platform::ThreadPool> Provider<platform::ThreadPool>::create() {
  return std::make_unique<platform::ThreadPool>(WORKER_COUNT);
}

std::unique_ptr<logcat::InputManager> Provider<logcat::InputManager>::create(
    logcat::Looper& i_looper) {
  return std::make_unique<logcat::InputManager>(i_looper);
}

std::unique_ptr<logcat::Session> Provider<logcat::Session>::create(
    const logcat::Ports i_ports, std::shared_ptr<logcat::Looper> i_looper,
    std::function<void()> i_wake) {
  return std::make_unique<logcat::Session>(i_ports, std::move(i_looper),
                                           logcat::SessionSettings{},
                                           std::move(i_wake));
}

}  // namespace iv::cli
