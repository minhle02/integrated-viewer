#pragma once

#include <cstdint>
#include <memory>
#include <string_view>

#include "iv/base/LogHandler.h"
#include "iv/host/FrameWriter.h"

namespace iv::host {

// Sends what is logged to the host as log frames, for the host to keep. A
// message above the level is dropped: it has been formatted by then, which is
// what a call at that level costs. A fatal message is also written to stderr,
// as the process ends right after it. Any thread may log.
class FrameLogHandler final : public base::LogHandler {
 public:
  // i_level is one of the IV_LOG_LEVEL_* of iv/base/Log.h: the most chatty
  // level that is sent. The writer is shared, so that a thread that logs as
  // the program ends never reaches one that is gone.
  FrameLogHandler(std::shared_ptr<FrameWriter> i_writer, uint8_t i_level);

  void fatal(std::string_view i_log) override;
  void error(std::string_view i_log) override;
  void warning(std::string_view i_log) override;
  void info(std::string_view i_log) override;
  void debug(std::string_view i_log) override;
  void verbose(std::string_view i_log) override;

 private:
  void send(uint8_t i_severity, std::string_view i_log);

  std::shared_ptr<FrameWriter> m_writer;
  uint8_t m_level;
};

}  // namespace iv::host
