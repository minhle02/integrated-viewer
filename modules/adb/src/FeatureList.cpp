#include "iv/adb/FeatureList.h"

#include <cstddef>

#include "HexLength.h"

namespace iv::adb {
namespace {

std::string_view trimmed(const std::string_view i_text) {
  const size_t first = i_text.find_first_not_of(" \t\r\n");
  if (first == std::string_view::npos) {
    return {};
  }
  const size_t last = i_text.find_last_not_of(" \t\r\n");
  return i_text.substr(first, last - first + 1U);
}

}  // namespace

std::optional<std::vector<std::string>> FeatureList::parse(
    const std::string_view i_text) {
  if (i_text.size() < HexLength::DIGITS) {
    return std::nullopt;
  }
  const std::optional<size_t> size =
      HexLength::parse(i_text.substr(0U, HexLength::DIGITS));
  if (!size || i_text.size() < HexLength::DIGITS + *size) {
    return std::nullopt;
  }
  std::vector<std::string> out;
  std::string_view list = i_text.substr(HexLength::DIGITS, *size);
  while (!list.empty()) {
    const size_t comma = list.find(',');
    const std::string_view name = trimmed(list.substr(0U, comma));
    if (!name.empty()) {
      out.emplace_back(name);
    }
    if (comma == std::string_view::npos) {
      break;
    }
    list.remove_prefix(comma + 1U);
  }
  return out;
}

}  // namespace iv::adb
