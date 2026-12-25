#pragma once

#include <cstddef>
#include <deque>
#include <optional>
#include <span>
#include <string>

namespace iv::scrcpy {

// What the server wrote in its shell, cut in lines, for the reason of a
// failure. It does no I/O.
class ServerLog {
 public:
  // The lines are kept for the reason of a failure: this many of the last.
  static constexpr size_t KEPT_LINES = 20U;

  void add(std::span<const std::byte> i_bytes);

  // The shell ended: the line that was not whole is a line too.
  void finish();

  bool isEnded() const { return m_ended; }

  // Why the server ended, if it said: its first error line, or else the last
  // line that it wrote.
  std::optional<std::string> reason() const;

 private:
  void addLine(std::string i_line);

  std::string m_partial;
  std::deque<std::string> m_lines;
  std::optional<std::string> m_error;
  bool m_ended = false;
};

}  // namespace iv::scrcpy
