#pragma once

// What a painter of the log reads and gives, as data. The window makes it from
// what the log views hold: the plugins know nothing of logcat.

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "iv/ui/RowStyle.h"

namespace iv::plugin {

enum LogPanel : uint8_t {
  LOG_PANEL_LOG = 0,
  LOG_PANEL_SEARCH,
  LOG_PANEL_MAX,
};

// The fields of a row that a paint may name.
enum LogField : uint8_t {
  LOG_FIELD_TIME = 0,
  LOG_FIELD_PID,
  LOG_FIELD_TID,
  LOG_FIELD_LEVEL,
  LOG_FIELD_TAG,
  LOG_FIELD_MESSAGE,
  LOG_FIELD_MAX,
};

// A part of a text, in bytes.
struct LogRange {
  uint32_t offset = 0U;
  uint32_t length = 0U;
  bool operator==(const LogRange&) const = default;
};

// One row. The texts need only stay for the call.
struct LogLineView {
  std::string_view time;
  std::optional<int64_t> pid;
  std::optional<int64_t> tid;
  std::string_view level;  // "I", or empty
  std::string_view tag;
  std::string_view message;
  std::string_view text;  // the search line
  // Where each field is in text. An empty one has length 0.
  std::array<LogRange, LOG_FIELD_MAX> parts{};
};

struct LogMatch {
  LogRange whole;
  // In the order of the groups. One that took no part has none.
  std::vector<std::optional<LogRange>> groups;
};

// Finds the matches of one query, as the app does.
class LogMatcher {
 public:
  LogMatcher() = default;
  virtual ~LogMatcher() = default;
  LogMatcher(const LogMatcher&) = delete;
  LogMatcher& operator=(const LogMatcher&) = delete;
  LogMatcher(LogMatcher&&) = delete;
  LogMatcher& operator=(LogMatcher&&) = delete;

  // Appends the matches of i_text from i_from on, in order.
  virtual void matches(std::string_view i_text, size_t i_from,
                       std::vector<LogMatch>& o_matches) const = 0;
};

// One query: the active search, or a field of a filter.
struct LogQuery {
  std::string pattern;
  bool ignoreCase = false;
  // Of the active search: the text as typed, whether it is a regular
  // expression, and where each group is in it.
  std::string text;
  bool regex = false;
  std::vector<LogRange> groups;
  std::shared_ptr<const LogMatcher> matcher;
};

// A filter, or the quick filter, which has no name, kind or color.
struct LogFilterView {
  std::string name;
  std::string kind;  // "positive", "negative" or "color"
  std::vector<std::string> levels;
  std::optional<LogQuery> pid;
  std::optional<LogQuery> tid;
  std::optional<LogQuery> tag;
  std::optional<LogQuery> message;
  std::optional<LogQuery> line;
  std::optional<std::string> color;  // "blue lighter"
  std::string style;                 // "color" or "highlight"
};

// What is applied to the log now.
struct LogContext {
  std::optional<LogQuery> search;
  LogFilterView quick;
  std::vector<LogFilterView> filters;  // those that are on
};

// One paint. Its place is in the search line, or in the text of the search for
// a paint of the query.
struct LogPaint {
  bool wholeRow = false;  // then range says nothing
  LogRange range;
  ui::UserLook look;
};

}  // namespace iv::plugin
