#pragma once

#include <iostream>
#include <mutex>
#include <string_view>

#include "iv/base/LogHandler.h"

namespace iv::base {

// fatal/error/warning go to stderr, the rest to stdout: the usual Unix
// convention, and on the web build (Emscripten), the difference between
// landing in the browser's console as a plain console.log versus a red
// console.error that index.html's page status also picks up.
//
// Any thread may log. One line is written at a time, so lines never interleave.
class ConsoleLogHandler final : public LogHandler {
 public:
  void fatal(const std::string_view i_log) override {
    write(std::cerr, "[FATAL] ", i_log);
  }
  void error(const std::string_view i_log) override {
    write(std::cerr, "[ERROR] ", i_log);
  }
  void warning(const std::string_view i_log) override {
    write(std::cerr, "[WARNING] ", i_log);
  }
  void info(const std::string_view i_log) override {
    write(std::cout, "[INFO] ", i_log);
  }
  void debug(const std::string_view i_log) override {
    write(std::cout, "[DEBUG] ", i_log);
  }
  void verbose(const std::string_view i_log) override {
    write(std::cout, "[VERBOSE] ", i_log);
  }

 private:
  void write(std::ostream& o_stream, const std::string_view i_prefix,
             const std::string_view i_log) {
    const std::lock_guard lock(m_mutex);
    o_stream << i_prefix << i_log << "\n";
  }

  std::mutex m_mutex;  // one for both streams, which share a terminal
};

}  // namespace iv::base
