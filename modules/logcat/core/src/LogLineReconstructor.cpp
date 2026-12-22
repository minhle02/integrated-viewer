#include "iv/logcat/core/LogLineReconstructor.h"

#include <string_view>

namespace iv::logcat {

void LogLineReconstructor::build(const LogLine& i_line, std::string& o_out,
                                 ShownParts* const o_parts) {
  o_out.clear();
  if (o_parts != nullptr) {
    *o_parts = {};
  }
  if (i_line.level == LOG_LEVEL_UNKNOWN) {
    o_out.append(i_line.message);
    if (o_parts != nullptr) {
      o_parts->parts[SHOWN_FIELD_MESSAGE] = {0U, o_out.size()};
    }
    return;
  }
  // Adds one part, after a space if anything comes before it.
  const auto add = [&o_out, o_parts](const ShownField i_field,
                                     const std::string_view i_first,
                                     const std::string_view i_second = {}) {
    if (i_first.empty() && i_second.empty()) {
      return;
    }
    if (!o_out.empty()) {
      o_out.push_back(' ');
    }
    const size_t offset = o_out.size();
    o_out.append(i_first);
    if (!i_first.empty() && !i_second.empty()) {
      o_out.push_back(' ');
    }
    o_out.append(i_second);
    if (o_parts != nullptr) {
      o_parts->parts.at(i_field) = {offset, o_out.size() - offset};
    }
  };
  add(SHOWN_FIELD_TIME, i_line.date, i_line.clockTime);
  add(SHOWN_FIELD_PID, i_line.pid);
  add(SHOWN_FIELD_TID, i_line.tid);
  add(SHOWN_FIELD_LEVEL, i_line.levelText);
  add(SHOWN_FIELD_TAG, i_line.tag);
  // Right after the tag, or after a space if there is no tag. It is in no part.
  if (i_line.tag.empty() && !o_out.empty()) {
    o_out.push_back(' ');
  }
  o_out.push_back(':');
  add(SHOWN_FIELD_MESSAGE, i_line.message);
}

}  // namespace iv::logcat
