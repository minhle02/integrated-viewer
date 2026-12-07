#pragma once

#include <optional>
#include <string_view>

#include "iv/logcat/core/LogLine.h"

namespace iv::logcat {

class LogLineParser {
 public:
  /**
   * @brief Parses one logcat line in threadtime format.
   *
   * The expected layout, where the year is optional, is:
   * @code
   * [YYYY-]MM-DD HH:MM:SS.mmm  PID  TID L TAG     : message
   * @endcode
   *
   * - The level `L` is one of `V`, `D`, `I`, `W`, `E`, `F` or `S`.
   * - The tag ends at the first `": "`, and its trailing padding is removed.
   *   A line ending in `':'` has an empty message.
   * - The message keeps its indentation after the one space following `':'`.
   * - A trailing `'\r'` is ignored.
   *
   * The date and time are not fully validated: month and day must be digits,
   * and the clock only has to be present.
   *
   * @param[in] i_line One line, without its `'\n'`.
   *
   * @return The parsed fields, or `std::nullopt` if the line does not match,
   *         such as `--------- beginning of main`.
   *
   * `date` is `MM-DD` or `YYYY-MM-DD`, and `clockTime` the field after it, as
   * written. `text` is the whole line, without a trailing `'\r'`.
   *
   * @warning The fields are views into `i_line`. They are valid only while the
   * text behind `i_line` is alive and unchanged.
   */
  static std::optional<LogLine> parse(const std::string_view i_line);

  /**
   * @brief Reads any line: as parse does if it is logcat, and otherwise as a
   * line with only a message.
   *
   * A line that is not logcat, such as `--------- beginning of crash`, has
   * level unknown, its whole text, without a trailing `'\r'`, as both `text`
   * and `message`, and every other field empty.
   *
   * @param[in] i_line One line, without its `'\n'`.
   *
   * @return The fields, which are views into `i_line`, as with parse.
   */
  static LogLine read(const std::string_view i_line);
};

}  // namespace iv::logcat
