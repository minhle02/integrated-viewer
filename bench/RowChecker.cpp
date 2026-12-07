#include "RowChecker.h"

#include <charconv>
#include <cstddef>
#include <format>
#include <memory>
#include <string>
#include <system_error>

#include "iv/logcat/api/RowText.h"

namespace iv::bench {
namespace {

// In the order of LogLevel.
constexpr std::string_view LEVEL_LETTERS = "?VDIWEFS";
constexpr uint32_t CRC_POLYNOMIAL = 0xEDB88320U;

}  // namespace

bool RowChecker::isRight(const logcat::Row& i_row) {
  const std::string_view message = logcat::RowText::of(i_row, i_row.message);
  // A line that is not logcat has no marker. It is right if it has only a
  // message, which is its whole line.
  if (i_row.level == logcat::LOG_LEVEL_UNKNOWN) {
    return i_row.clockTime.length == 0U && i_row.pid.length == 0U &&
           i_row.tid.length == 0U && i_row.tag.length == 0U &&
           message == i_row.line;
  }
  const size_t marker = message.rfind(" @");
  const size_t hash = message.rfind('#');
  if (marker == std::string_view::npos || hash == std::string_view::npos ||
      hash < marker) {
    return false;
  }

  const std::string place =
      std::format("{}:{}", i_row.id.segment, i_row.id.line);
  if (message.substr(marker + 2U, hash - marker - 2U) != place) {
    return false;
  }

  const std::string_view digits = message.substr(hash + 1U);
  const char* const begin = std::to_address(digits.begin());
  const char* const end = std::to_address(digits.end());
  uint32_t expected = 0U;
  const auto [stop, error] = std::from_chars(begin, end, expected, 16);
  if (error != std::errc{} || stop != end) {
    return false;
  }

  const std::string fields = std::format(
      "{}|{}|{}|{}|{}|", logcat::RowText::time(i_row),
      logcat::RowText::of(i_row, i_row.pid),
      logcat::RowText::of(i_row, i_row.tid), LEVEL_LETTERS[i_row.level],
      logcat::RowText::of(i_row, i_row.tag));
  return addToCrc(addToCrc(0U, fields), message.substr(0U, marker)) == expected;
}

uint32_t RowChecker::addToCrc(const uint32_t i_crc,
                              const std::string_view i_text) {
  uint32_t crc = ~i_crc;
  for (const char character : i_text) {
    crc ^= static_cast<uint8_t>(character);
    for (uint32_t bit = 0U; bit < 8U; ++bit) {
      crc = (crc >> 1U) ^ ((crc & 1U) != 0U ? CRC_POLYNOMIAL : 0U);
    }
  }
  return ~crc;
}

}  // namespace iv::bench
