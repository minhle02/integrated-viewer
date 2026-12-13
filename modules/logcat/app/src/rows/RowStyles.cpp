#include "iv/logcat/app/rows/RowStyles.h"

#include "iv/logcat/app/filters/RowColor.h"
#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/core/LogLine.h"

namespace iv::logcat {

std::optional<ui::RowStyle> RowStyles::of(
    const RowListState& i_list, const std::vector<FilterItem>& i_filters,
    const uint64_t i_row) {
  const Row* const row = RowList::at(i_list, i_row);
  if (row == nullptr) {
    return std::nullopt;
  }
  ui::RowStyle style;
  if (const auto color =
          RowColor::of(i_filters, RowList::marksAt(i_list, i_row))) {
    // A filter's color takes the whole row.
    style.mark = static_cast<ui::MarkColor>(*color % ui::MARK_COLOR_MAX);
    style.wholeRow = true;
  } else if (row->level == LOG_LEVEL_WARNING) {
    style.mark = ui::MARK_COLOR_YELLOW;
  } else if (row->level == LOG_LEVEL_ERROR || row->level == LOG_LEVEL_FATAL) {
    style.mark = ui::MARK_COLOR_RED;
  } else if (row->level == LOG_LEVEL_UNKNOWN) {
    // A line that is not logcat, kept apart from verbose and debug ones.
    style.faint = true;
  } else {
    style.dim =
        row->level == LOG_LEVEL_VERBOSE || row->level == LOG_LEVEL_DEBUG;
  }
  return style;
}

}  // namespace iv::logcat
