#pragma once

#include <cstdint>
#include <string_view>

namespace iv::logcat {

enum LogLevel : uint8_t {
  LOG_LEVEL_UNKNOWN = 0,
  LOG_LEVEL_VERBOSE,
  LOG_LEVEL_DEBUG,
  LOG_LEVEL_INFO,
  LOG_LEVEL_WARNING,
  LOG_LEVEL_ERROR,
  LOG_LEVEL_FATAL,
  LOG_LEVEL_SILENT,
  LOG_LEVEL_MAX,
};

struct LogLine {
  std::string_view time;
  std::string_view pid;  // digits, as written
  std::string_view tid;
  LogLevel level = LOG_LEVEL_UNKNOWN;
  std::string_view levelText;  // the letter the level was read from
  std::string_view tag;
  std::string_view message;
  std::string_view text;  // the whole line, without its line ending
};

}  // namespace iv::logcat
