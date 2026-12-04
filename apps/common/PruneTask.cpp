#include "PruneTask.h"

#include <chrono>
#include <cstdio>
#include <exception>

#include "iv/base/Log.h"

namespace iv::apps {
namespace {

// How long a capture is kept after it was last written.
constexpr std::chrono::hours KEPT{72};

// fputs is used because it cannot throw. PruneTask::run() is noexcept, so
// logging, which might itself throw, is swallowed rather than let escape.
void report(const char* const i_message) {
  try {
    IV_LOG_ERROR("{}", i_message);
  } catch (...) {
  }
  std::fputs("iv: old captures: ", stderr);
  std::fputs(i_message, stderr);
  std::fputs("\n", stderr);
}

}  // namespace

PruneTask::PruneTask(ports::TempFileStore& i_captures)
    : m_captures(i_captures) {}

ports::TaskPriority PruneTask::priority() const {
  return ports::TASK_PRIORITY_LOW;
}

void PruneTask::run() noexcept {
  try {
    const auto removed =
        m_captures.removeOlderThan(std::chrono::system_clock::now() - KEPT);
    if (!removed) {
      report(removed.error().message.c_str());
    }
  } catch (const std::exception& error) {
    report(error.what());
  } catch (...) {
    report("unknown error");
  }
}

}  // namespace iv::apps
