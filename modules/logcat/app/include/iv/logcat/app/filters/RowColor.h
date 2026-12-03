#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/core/Filter.h"

namespace iv::logcat {

class RowColor {
 public:
  // The color of a row that these filters match, by the user's order now: that
  // of the first matching color filter that is on, or else that of the first
  // matching positive one, which may have none.
  static std::optional<uint8_t> of(const std::vector<FilterItem>& i_items,
                                   const std::span<const FilterId> i_matching);
};

}  // namespace iv::logcat
