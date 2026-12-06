#pragma once

#include <cstdio>
#include <mutex>
#include <string_view>

#include "iv/base/LogHandler.h"

namespace iv::cli {

// The tool's own output is on stdout, and its tests read stdout and stderr
// exactly. So only warnings and worse are written, to stderr; info, debug and
// verbose are dropped.
//
// Any thread may log. One line is written at a time, so lines never interleave.
class CliLogHandler final : public base::LogHandler {
 public:
  void fatal(const std::string_view i_log) override { write("FATAL", i_log); }
  void error(const std::string_view i_log) override { write("ERROR", i_log); }
  void warning(const std::string_view i_log) override {
    write("WARNING", i_log);
  }
  void info(const std::string_view /*i_log*/) override {}
  void debug(const std::string_view /*i_log*/) override {}
  void verbose(const std::string_view /*i_log*/) override {}

 private:
  void write(const std::string_view i_level, const std::string_view i_log) {
    const std::lock_guard lock(m_mutex);
    std::fprintf(stderr, "[%.*s] %.*s\n", static_cast<int>(i_level.size()),
                 i_level.data(), static_cast<int>(i_log.size()), i_log.data());
  }

  std::mutex m_mutex;
};

}  // namespace iv::cli
