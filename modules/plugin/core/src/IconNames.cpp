#include "iv/plugin/core/IconNames.h"

#include <algorithm>
#include <array>

namespace iv::plugin {
namespace {

struct IconName {
  std::string_view name;
  uint32_t codepoint;
};

// Sorted by name.
constexpr auto TABLE = std::to_array<IconName>({
#include "IconNameData.inc"
});

// The code points are in the private use area, so 3 bytes of UTF-8.
constexpr uint32_t UTF8_THREE_BYTES_FIRST = 0x800U;
constexpr uint32_t UTF8_THREE_BYTES_LAST = 0xFFFFU;

}  // namespace

std::optional<uint32_t> IconNames::codepointOf(const std::string_view i_name) {
  const auto found =
      std::ranges::lower_bound(TABLE, i_name, {}, &IconName::name);
  if (found == TABLE.end() || found->name != i_name) {
    return std::nullopt;
  }
  return found->codepoint;
}

std::optional<std::string> IconNames::glyphOf(const std::string_view i_name) {
  const std::optional<uint32_t> code = codepointOf(i_name);
  if (!code || *code < UTF8_THREE_BYTES_FIRST ||
      *code > UTF8_THREE_BYTES_LAST) {
    return std::nullopt;
  }
  std::string glyph;
  glyph.push_back(static_cast<char>(0xE0U | (*code >> 12U)));
  glyph.push_back(static_cast<char>(0x80U | ((*code >> 6U) & 0x3FU)));
  glyph.push_back(static_cast<char>(0x80U | (*code & 0x3FU)));
  return glyph;
}

}  // namespace iv::plugin
