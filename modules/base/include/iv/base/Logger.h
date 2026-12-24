#pragma once

#include <format>
#include <source_location>
#include <string>
#include <string_view>
#include <utility>

#include "iv/base/LogHandler.h"

namespace iv::base {

class Logger {
 public:
  Logger() = delete;

  template <typename... Args>
  static void fatal(std::string_view i_funcName,
                    std::source_location i_location, std::string_view i_fmtStr,
                    Args&&... i_args) {
    LogHandler::get()->fatal(getLogStr(i_funcName, i_location, i_fmtStr,
                                       std::forward<Args>(i_args)...));
  }

  template <typename... Args>
  static void error(std::string_view i_funcName,
                    std::source_location i_location, std::string_view i_fmtStr,
                    Args&&... i_args) {
    LogHandler::get()->error(getLogStr(i_funcName, i_location, i_fmtStr,
                                       std::forward<Args>(i_args)...));
  }

  template <typename... Args>
  static void warning(std::string_view i_funcName,
                      std::source_location i_location,
                      std::string_view i_fmtStr, Args&&... i_args) {
    LogHandler::get()->warning(getLogStr(i_funcName, i_location, i_fmtStr,
                                         std::forward<Args>(i_args)...));
  }

  template <typename... Args>
  static void info(std::string_view i_funcName, std::source_location i_location,
                   std::string_view i_fmtStr, Args&&... i_args) {
    LogHandler::get()->info(getLogStr(i_funcName, i_location, i_fmtStr,
                                      std::forward<Args>(i_args)...));
  }

  template <typename... Args>
  static void debug(std::string_view i_funcName,
                    std::source_location i_location, std::string_view i_fmtStr,
                    Args&&... i_args) {
    LogHandler::get()->debug(getLogStr(i_funcName, i_location, i_fmtStr,
                                       std::forward<Args>(i_args)...));
  }

  template <typename... Args>
  static void verbose(std::string_view i_funcName,
                      std::source_location i_location,
                      std::string_view i_fmtStr, Args&&... i_args) {
    LogHandler::get()->verbose(getLogStr(i_funcName, i_location, i_fmtStr,
                                         std::forward<Args>(i_args)...));
  }

 private:
  template <typename... Args>
  static std::string getLogStr(std::string_view i_funcName,
                               std::source_location i_location,
                               std::string_view i_fmtStr, Args&&... i_args) {
    // Not forwarded: make_format_args binds to lvalues only, and i_args named
    // here, whatever its reference type, is one.
    const std::string message =
        std::vformat(i_fmtStr, std::make_format_args(i_args...));

    std::string_view baseFileName = i_location.file_name();
    const std::size_t rightFileNamePos = baseFileName.rfind('/');
    if (rightFileNamePos != std::string_view::npos) {
      baseFileName = baseFileName.substr(rightFileNamePos + 1);
    }

    return std::format("[{}:{}][{}] {}", baseFileName, i_location.line(),
                       i_funcName, message);
  }
};

}  // namespace iv::base
