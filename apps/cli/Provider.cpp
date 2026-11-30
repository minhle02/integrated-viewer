#include "Provider.h"

#include <cstdint>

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

std::unique_ptr<ports::Executor> Provider<ports::Executor>::create() {
  return std::make_unique<platform::ThreadPool>(WORKER_COUNT);
}

std::unique_ptr<logcat::Engine> Provider<logcat::Engine>::create(
    const logcat::Ports i_ports) {
  return std::make_unique<logcat::Engine>(i_ports);
}

}  // namespace iv::cli
