#include "iv/logcat/ui/Format.h"

#include <array>
#include <format>

#include "iv/base/PathText.h"
#include "iv/logcat/core/LogLine.h"

namespace iv::logcat {

const char* Format::level(const uint8_t i_level) {
  constexpr std::array<const char*, LOG_LEVEL_MAX> LETTERS = {
      "?", "V", "D", "I", "W", "E", "F", "S"};
  return i_level < LETTERS.size() ? LETTERS.at(i_level) : "?";
}

std::string Format::count(const uint64_t i_count) {
  const std::string digits = std::to_string(i_count);
  std::string grouped;
  grouped.reserve(digits.size() + digits.size() / 3U);
  for (size_t index = 0U; index < digits.size(); ++index) {
    if (index > 0U && (digits.size() - index) % 3U == 0U) {
      grouped += ',';
    }
    grouped += digits[index];
  }
  return grouped;
}

std::string Format::size(const uint64_t i_bytes) {
  constexpr uint64_t KILO = 1000U;
  constexpr std::array<const char*, 4> UNITS = {"KB", "MB", "GB", "TB"};
  if (i_bytes < KILO) {
    return std::format("{} B", i_bytes);
  }
  // One decimal below 10, as "1.5 MB", and none above.
  auto value = static_cast<double>(i_bytes);
  size_t unit = 0U;
  do {
    value /= static_cast<double>(KILO);
    ++unit;
  } while (value >= static_cast<double>(KILO) && unit < UNITS.size());
  return value < 10.0 ? std::format("{:.1f} {}", value, UNITS.at(unit - 1U))
                      : std::format("{:.0f} {}", value, UNITS.at(unit - 1U));
}

std::string Format::fileName(const std::filesystem::path& i_path) {
  return base::PathText::utf8(i_path.filename());
}

std::string Format::conditions(const Predicate& i_predicate) {
  std::string text;
  const auto add = [&text](const std::string& i_part) {
    if (!text.empty()) {
      text += ", ";
    }
    text += i_part;
  };
  if (i_predicate.levels != 0U) {
    std::string levels = "levels:";
    for (uint8_t one = LOG_LEVEL_VERBOSE; one < LOG_LEVEL_MAX; ++one) {
      if ((i_predicate.levels & (1U << one)) != 0U) {
        levels += std::format(" {}", level(one));
      }
    }
    add(levels);
  }
  const auto field = [&add](const char* const i_name,
                            const std::optional<TextMatch>& i_match) {
    if (i_match) {
      add(std::format("{}: {}", i_name, i_match->pattern));
    }
  };
  field("pid", i_predicate.pid);
  field("tid", i_predicate.tid);
  field("tag", i_predicate.tag);
  field("message", i_predicate.message);
  return text;
}

}  // namespace iv::logcat
