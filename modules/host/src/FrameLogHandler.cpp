#include "iv/host/FrameLogHandler.h"

#include <chrono>
#include <cstdio>
#include <string>
#include <utility>

#include "iv/base/Log.h"

namespace iv::host {

FrameLogHandler::FrameLogHandler(std::shared_ptr<FrameWriter> i_writer,
                                 const uint8_t i_level)
    : m_writer(std::move(i_writer)), m_level(i_level) {}

void FrameLogHandler::fatal(const std::string_view i_log) {
  std::fprintf(stderr, "[FATAL] %.*s\n", static_cast<int>(i_log.size()),
               i_log.data());
  send(IV_LOG_LEVEL_FATAL, i_log);
}

void FrameLogHandler::error(const std::string_view i_log) {
  send(IV_LOG_LEVEL_ERROR, i_log);
}

void FrameLogHandler::warning(const std::string_view i_log) {
  send(IV_LOG_LEVEL_WARNING, i_log);
}

void FrameLogHandler::info(const std::string_view i_log) {
  send(IV_LOG_LEVEL_INFO, i_log);
}

void FrameLogHandler::debug(const std::string_view i_log) {
  send(IV_LOG_LEVEL_DEBUG, i_log);
}

void FrameLogHandler::verbose(const std::string_view i_log) {
  send(IV_LOG_LEVEL_VERBOSE, i_log);
}

void FrameLogHandler::send(const uint8_t i_severity,
                           const std::string_view i_log) {
  if (i_severity > m_level) {
    return;
  }
  const auto now = std::chrono::system_clock::now().time_since_epoch();
  m_writer->sendLog(LogRecord{
      i_severity,
      static_cast<uint64_t>(
          std::chrono::duration_cast<std::chrono::milliseconds>(now).count()),
      std::string(i_log), 0U});
}

}  // namespace iv::host
