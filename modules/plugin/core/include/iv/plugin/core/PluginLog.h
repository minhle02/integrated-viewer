#pragma once

#include <chrono>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <string>
#include <string_view>

namespace iv::plugin {

enum PluginLogLevel : uint8_t {
  PLUGIN_LOG_LEVEL_INFO = 0,  // print, and the load
  PLUGIN_LOG_LEVEL_WARNING,   // such as too many tasks
  PLUGIN_LOG_LEVEL_ERROR,     // an error that stopped the plugin
  PLUGIN_LOG_LEVEL_MAX,
};

struct PluginLogLine {
  std::chrono::system_clock::time_point time;
  PluginLogLevel level = PLUGIN_LOG_LEVEL_INFO;
  std::string text;
};

// The log of one plugin, as the settings page shows it: the last MOST_LINES
// lines. Used on the UI thread only.
class PluginLog {
 public:
  static constexpr size_t MOST_LINES = 500U;
  // A longer line is cut, at the start of a UTF-8 character, and ends in "…".
  static constexpr size_t MOST_LINE_BYTES = 1024U;

  // Adds the text. Each line of a text with line breaks is a line of the log.
  // The oldest lines go when there are more than MOST_LINES.
  void add(PluginLogLevel i_level, std::string_view i_text,
           std::chrono::system_clock::time_point i_time =
               std::chrono::system_clock::now());

  const std::deque<PluginLogLine>& lines() const { return m_lines; }

  // The count of all lines that were added, also those that went. A view
  // knows by it that a line came in.
  uint64_t added() const { return m_added; }

 private:
  std::deque<PluginLogLine> m_lines;
  uint64_t m_added = 0U;
};

}  // namespace iv::plugin
