#include "iv/plugin/core/CardFlow.h"

#include <algorithm>
#include <cmath>

namespace iv::plugin {

Columns CardFlow::columnsFor(const float i_width, const ColumnRule& i_rule) {
  Columns columns;
  columns.gap = i_rule.gap;
  if (i_rule.least + i_rule.gap > 0.0F) {
    const float fit =
        std::floor((i_width + i_rule.gap) / (i_rule.least + i_rule.gap));
    columns.count = fit < 1.0F ? 1U : static_cast<uint32_t>(fit);
  }
  const auto count = static_cast<float>(columns.count);
  columns.width =
      std::max(0.0F, (i_width - i_rule.gap * (count - 1.0F)) / count);
  return columns;
}

Flowed CardFlow::flow(const std::span<const float> i_heights,
                      const Columns& i_columns) {
  // The top of the next card in each column.
  std::vector<float> tops(std::max(i_columns.count, 1U), 0.0F);
  Flowed flowed;
  flowed.at.reserve(i_heights.size());
  for (const float height : i_heights) {
    // min_element gives the first of equal ones: the left column.
    const auto shortest = std::ranges::min_element(tops);
    const auto column = static_cast<float>(shortest - tops.begin());
    flowed.at.push_back(
        {column * (i_columns.width + i_columns.gap), *shortest});
    flowed.height = std::max(flowed.height, *shortest + height);
    *shortest += height + i_columns.gap;
  }
  return flowed;
}

}  // namespace iv::plugin
