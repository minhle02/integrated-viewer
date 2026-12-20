#include "iv/plugin/core/KeyNames.h"

#include <algorithm>
#include <array>

namespace iv::plugin {
namespace {

struct KeyName {
  std::string_view name;
  uint32_t code;
};

// Sorted by name.
constexpr auto TABLE = std::to_array<KeyName>({
#include "KeyNameData.inc"
});

}  // namespace

std::optional<uint32_t> KeyNames::codeOf(const std::string_view i_name) {
  const auto found =
      std::ranges::lower_bound(TABLE, i_name, {}, &KeyName::name);
  if (found == TABLE.end() || found->name != i_name) {
    return std::nullopt;
  }
  return found->code;
}

}  // namespace iv::plugin
