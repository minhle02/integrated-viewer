#pragma once

#include <iostream>
#include <string_view>

#include "iv/base/LogHandler.h"

namespace iv::base {

// fatal/error/warning go to stderr, the rest to stdout: the usual Unix
// convention, and on the web build (Emscripten), the difference between
// landing in the browser's console as a plain console.log versus a red
// console.error that index.html's page status also picks up.
class ConsoleLogHandler final : public LogHandler {
 public:
  void fatal(const std::string_view i_log) override {
    std::cerr << "[FATAL] " << i_log << "\n";
  }
  void error(const std::string_view i_log) override {
    std::cerr << "[ERROR] " << i_log << "\n";
  }
  void warning(const std::string_view i_log) override {
    std::cerr << "[WARNING] " << i_log << "\n";
  }
  void info(const std::string_view i_log) override {
    std::cout << "[INFO] " << i_log << "\n";
  }
  void debug(const std::string_view i_log) override {
    std::cout << "[DEBUG] " << i_log << "\n";
  }
  void verbose(const std::string_view i_log) override {
    std::cout << "[VERBOSE] " << i_log << "\n";
  }
};

}  // namespace iv::base
