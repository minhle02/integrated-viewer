#pragma once

#include <chrono>
#include <condition_variable>
#include <cstddef>
#include <deque>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "iv/scrcpy/core/DisplayList.h"

namespace iv::scrcpy {

// What the server wrote in the shell, cut in lines. The thread that reads the
// shell adds to it, and others ask what it says.
class ServerLog {
 public:
  // The lines are kept for the reason of a failure: this many of the last.
  static constexpr size_t KEPT_LINES = 20U;

  void add(const std::span<const std::byte> i_bytes);

  // The shell ended: the line that was not whole is a line too.
  void finish();

  bool isEnded();

  // Waits at most i_limit for the end of the shell.
  bool waitEnded(const std::chrono::milliseconds i_limit);

  // Why the server ended, if it said: its first error line, or else the last
  // line that it wrote.
  std::optional<std::string> reason();

  // The displays that it listed.
  std::vector<Display> displays();

 private:
  void addLine(std::string i_line);

  std::mutex m_mutex;
  std::condition_variable m_changed;
  std::string m_partial;
  std::deque<std::string> m_lines;
  std::optional<std::string> m_error;
  std::vector<Display> m_displays;
  bool m_ended = false;
};

}  // namespace iv::scrcpy
