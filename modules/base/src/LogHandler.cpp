#include "iv/base/LogHandler.h"

#include <memory>
#include <mutex>
#include <utility>

#if defined(_WIN32)
#include "iv/base/WindowsLogHandler.h"
#else
#include "iv/base/ConsoleLogHandler.h"
#endif

namespace iv::base {
namespace {

std::mutex& mutex() {
  static std::mutex instance;
  return instance;
}

std::unique_ptr<LogHandler> makeDefaultHandler() {
#if defined(_WIN32)
  // A GUI-subsystem app has no console for stdout to reach.
  return std::make_unique<WindowsLogHandler>();
#else
  return std::make_unique<ConsoleLogHandler>();
#endif
}

std::shared_ptr<LogHandler>& instance() {
  static std::shared_ptr<LogHandler> handler = makeDefaultHandler();
  return handler;
}

}  // namespace

std::shared_ptr<LogHandler> LogHandler::get() {
  const std::lock_guard lock(mutex());
  return instance();
}

void LogHandler::setHandler(std::shared_ptr<LogHandler> i_handler) {
  const std::lock_guard lock(mutex());
  instance() = std::move(i_handler);
}

}  // namespace iv::base
