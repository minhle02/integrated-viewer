#include "iv/plugin/core/PluginLog.h"

#include <utility>

namespace iv::plugin {
namespace {

constexpr std::string_view ELLIPSIS = "\xe2\x80\xa6";

// The line, cut at MOST_LINE_BYTES, not in the middle of a character.
std::string cut(std::string_view i_line) {
  if (i_line.size() <= PluginLog::MOST_LINE_BYTES) {
    return std::string(i_line);
  }
  size_t end = PluginLog::MOST_LINE_BYTES - ELLIPSIS.size();
  // A byte 10xxxxxx continues a character.
  while (end > 0U &&
         (static_cast<unsigned char>(i_line[end]) & 0xC0U) == 0x80U) {
    --end;
  }
  std::string text(i_line.substr(0U, end));
  text += ELLIPSIS;
  return text;
}

}  // namespace

void PluginLog::add(const PluginLogLevel i_level, std::string_view i_text,
                    const std::chrono::system_clock::time_point i_time) {
  while (true) {
    const size_t end = i_text.find('\n');
    std::string_view line = i_text.substr(0U, end);
    if (line.ends_with('\r')) {
      line.remove_suffix(1U);
    }
    m_lines.push_back({.time = i_time, .level = i_level, .text = cut(line)});
    ++m_added;
    if (m_lines.size() > MOST_LINES) {
      m_lines.pop_front();
    }
    if (end == std::string_view::npos) {
      break;
    }
    i_text.remove_prefix(end + 1U);
  }
}

}  // namespace iv::plugin
