#include "PruneTask.h"

#include <chrono>
#include <cstdio>
#include <exception>

#include "iv/base/Log.h"

namespace iv::apps {
namespace {

// fputs is used because it cannot throw. PruneTask::run() is noexcept, so
// logging, which might itself throw, is swallowed rather than let escape.
void report(const char* const i_message) {
  try {
    IV_LOG_ERROR("{}", i_message);
  } catch (...) {
    std::fputs("(not logged) ", stderr);
  }
  std::fputs("iv: old captures: ", stderr);
  std::fputs(i_message, stderr);
  std::fputs("\n", stderr);
}

}  // namespace

PruneTask::PruneTask(ports::TempFileStore& i_captures,
                     const std::chrono::hours i_kept)
    : m_captures(i_captures), m_kept(i_kept) {}

ports::TaskPriority PruneTask::priority() const {
  return ports::TASK_PRIORITY_LOW;
}

void PruneTask::run() noexcept {
  try {
    const auto removed =
        m_captures.removeOlderThan(std::chrono::system_clock::now() - m_kept);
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
