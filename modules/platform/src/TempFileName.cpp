#include "iv/platform/TempFileName.h"

#include <algorithm>
#include <format>

namespace iv::platform {
namespace {

constexpr std::string_view SUFFIX = ".log";

}  // namespace

std::string TempFileName::make(const std::string_view i_prefix,
                               const int64_t i_time) {
  return std::format("{}-{}{}", i_prefix, i_time, SUFFIX);
}

bool TempFileName::isOwn(const std::string_view i_prefix,
                         const std::string_view i_name) {
  // The prefix, a dash and the suffix, with at least one digit between.
  if (i_name.size() <= i_prefix.size() + 1U + SUFFIX.size() ||
      !i_name.starts_with(i_prefix) || i_name[i_prefix.size()] != '-' ||
      !i_name.ends_with(SUFFIX)) {
    return false;
  }
  const std::string_view digits =
      i_name.substr(i_prefix.size() + 1U,
                    i_name.size() - i_prefix.size() - 1U - SUFFIX.size());
  return std::ranges::all_of(digits, [](const char i_character) {
    return i_character >= '0' && i_character <= '9';
  });
}

}  // namespace iv::platform
