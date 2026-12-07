#include "iv/logcat/core/LogcatLine.h"

#include <cstddef>
#include <string_view>

namespace iv::logcat {
namespace {

constexpr size_t ID_WIDTH = 5U;
constexpr size_t TAG_WIDTH = 8U;

// Plain appends: std::format costs about three times as much here.
void padLeft(const std::string_view i_text, const size_t i_width,
             std::string& o_out) {
  if (i_text.size() < i_width) {
    o_out.append(i_width - i_text.size(), ' ');
  }
  o_out.append(i_text);
}

}  // namespace

void LogcatLine::build(const LogLine& i_line, std::string& o_out) {
  o_out.clear();
  if (i_line.level == LOG_LEVEL_UNKNOWN) {
    o_out.append(i_line.message);
    return;
  }
  o_out.append(i_line.date);
  o_out.push_back(' ');
  o_out.append(i_line.clockTime);
  o_out.push_back(' ');
  padLeft(i_line.pid, ID_WIDTH, o_out);
  o_out.push_back(' ');
  padLeft(i_line.tid, ID_WIDTH, o_out);
  o_out.push_back(' ');
  o_out.append(i_line.levelText);
  o_out.push_back(' ');
  o_out.append(i_line.tag);
  if (i_line.tag.size() < TAG_WIDTH) {
    o_out.append(TAG_WIDTH - i_line.tag.size(), ' ');
  }
  o_out.append(": ");
  o_out.append(i_line.message);
}

}  // namespace iv::logcat
