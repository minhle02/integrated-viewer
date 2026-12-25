#pragma once

#if !defined(_WIN32)
#error "WindowsLogHandler.h is Windows-only"
#endif

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <cstdio>
#include <filesystem>
#include <format>
#include <string>
#include <string_view>

#include "iv/base/LogHandler.h"

namespace iv::base {

// A GUI-subsystem app (apps/integrated-desktop, apps/ui-gallery) has no
// console for stdout/stderr to reach, so writes go to a file beside the
// executable instead, mirrored to OutputDebugString for a debugger or DebugView
// attached while it runs.
class WindowsLogHandler final : public LogHandler {
 public:
  void fatal(const std::string_view i_log) override { write("FATAL", i_log); }
  void error(const std::string_view i_log) override { write("ERROR", i_log); }
  void warning(const std::string_view i_log) override {
    write("WARNING", i_log);
  }
  void info(const std::string_view i_log) override { write("INFO", i_log); }
  void debug(const std::string_view i_log) override { write("DEBUG", i_log); }
  void verbose(const std::string_view i_log) override {
    write("VERBOSE", i_log);
  }

 private:
  static const std::filesystem::path& logPath() {
    static const std::filesystem::path path = [] {
      wchar_t exePath[MAX_PATH]{};
      ::GetModuleFileNameW(nullptr, exePath, MAX_PATH);
      return std::filesystem::path(exePath).parent_path() / "iv.log";
    }();
    return path;
  }

  static void write(const char* const i_level, const std::string_view i_log) {
    const std::string line = std::format("[{}] {}", i_level, i_log);
    // Opened, written and closed on every call, not held open: a line
    // written this way survives even if the process dies immediately after,
    // which an open handle buffering it would not.
    if (FILE* const file = _wfopen(logPath().c_str(), L"a"); file != nullptr) {
      std::fputs(line.c_str(), file);
      std::fputc('\n', file);
      std::fclose(file);
    }
    ::OutputDebugStringA(line.c_str());
  }
};

}  // namespace iv::base
