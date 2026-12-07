#include "iv/logcat/core/LogLineParser.h"

#include <algorithm>
#include <cctype>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string_view>

namespace iv::logcat {

constexpr const char* const DATE_ALLOW_CHARS = "0123456789-";

namespace {

bool isDigitStr(const std::string_view i_str) {
  return !i_str.empty() &&
         std::all_of(i_str.begin(), i_str.end(),
                     [](const uint8_t i_char) { return std::isdigit(i_char); });
}

// Removes the next space-separated field from the front of o_rest and returns
// it. Returns an empty view when nothing is left.
std::string_view takeField(std::string_view& o_rest) {
  o_rest.remove_prefix(std::min(o_rest.find_first_not_of(' '), o_rest.size()));
  const std::string_view field = o_rest.substr(0, o_rest.find(' '));
  o_rest.remove_prefix(field.size());
  return field;
}

LogLevel toLevel(const std::string_view i_field) {
  if (i_field.size() != 1) {
    return LOG_LEVEL_UNKNOWN;
  }
  switch (i_field.front()) {
    case 'V':
      return LOG_LEVEL_VERBOSE;
    case 'D':
      return LOG_LEVEL_DEBUG;
    case 'I':
      return LOG_LEVEL_INFO;
    case 'W':
      return LOG_LEVEL_WARNING;
    case 'E':
      return LOG_LEVEL_ERROR;
    case 'F':
      return LOG_LEVEL_FATAL;
    case 'S':
      return LOG_LEVEL_SILENT;
    default:
      return LOG_LEVEL_UNKNOWN;
  }
}

}  // namespace

std::optional<LogLine> LogLineParser::parse(const std::string_view i_line) {
  // Files written on Windows end their lines with "\r\n".
  std::string_view text = i_line;
  if (text.ends_with('\r')) {
    text.remove_suffix(1);
  }

  // Valid logcat line starts with a number for the date
  const size_t dateStartIdx = text.find_first_of(DATE_ALLOW_CHARS);
  if (dateStartIdx != 0) {
    return std::nullopt;
  }

  const size_t dateEndIdx = text.find_first_not_of(DATE_ALLOW_CHARS);
  if (dateEndIdx == std::string_view::npos) {
    return std::nullopt;
  }
  const size_t dateStrSize = dateEndIdx - dateStartIdx;

  if (dateStrSize == 10) {
    // With years
    const auto year = text.substr(0, 4);
    if (false == isDigitStr(year)) {
      return std::nullopt;
    }

    const auto month = text.substr(5, 2);
    if (false == isDigitStr(month)) {
      return std::nullopt;
    }

    const auto day = text.substr(8, 2);
    if (false == isDigitStr(day)) {
      return std::nullopt;
    }
  } else if (dateStrSize == 5) {
    const auto month = text.substr(0, 2);
    if (false == isDigitStr(month)) {
      return std::nullopt;
    }

    const auto day = text.substr(3, 2);
    if (false == isDigitStr(day)) {
      return std::nullopt;
    }
  } else {
    return std::nullopt;
  }

  // The rest is: <clock> <pid> <tid> <level> <tag>: <message>
  std::string_view rest = text.substr(dateEndIdx);

  const std::string_view clock = takeField(rest);
  if (clock.empty()) {
    return std::nullopt;
  }

  LogLine line{};
  line.text = text;
  line.date = text.substr(0, dateEndIdx);
  line.clockTime = clock;

  line.pid = takeField(rest);
  line.tid = takeField(rest);
  if (!isDigitStr(line.pid) || !isDigitStr(line.tid)) {
    return std::nullopt;
  }

  line.levelText = takeField(rest);
  line.level = toLevel(line.levelText);
  if (line.level == LOG_LEVEL_UNKNOWN || !rest.starts_with(' ')) {
    return std::nullopt;
  }
  rest.remove_prefix(1);

  // Tags may contain ':' and messages often contain ": ", so the tag ends at
  // the first ": ". A trailing ':' means the message is empty.
  size_t separatorIdx = rest.find(": ");
  if (separatorIdx == std::string_view::npos) {
    if (!rest.ends_with(':')) {
      return std::nullopt;
    }
    separatorIdx = rest.size() - 1;
  }

  // Tags are padded with spaces. find_last_not_of returns npos for an empty
  // tag, and npos + 1 is 0.
  const std::string_view paddedTag = rest.substr(0, separatorIdx);
  line.tag = paddedTag.substr(0, paddedTag.find_last_not_of(' ') + 1);

  // Skip ':' and one space only, to keep the indentation of stack traces.
  line.message = rest.substr(std::min(separatorIdx + 2, rest.size()));

  return line;
}

LogLine LogLineParser::read(const std::string_view i_line) {
  if (std::optional<LogLine> parsed = parse(i_line)) {
    return *parsed;
  }
  std::string_view text = i_line;
  if (text.ends_with('\r')) {
    text.remove_suffix(1);
  }
  LogLine line{};
  line.text = text;
  line.message = text;
  return line;
}

}  // namespace iv::logcat
