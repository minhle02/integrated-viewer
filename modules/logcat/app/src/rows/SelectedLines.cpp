#include "iv/logcat/app/rows/SelectedLines.h"

#include <algorithm>
#include <cstdint>

#include "iv/logcat/api/Request.h"
#include "iv/logcat/app/copy/CopyLine.h"
#include "iv/ui/TableSelect.h"

namespace iv::logcat {

void SelectedLines::keep(RowListState& o_state) {
  if (!o_state.selection) {
    o_state.picked.clear();
    return;
  }
  const ui::RowRange selected = ui::TableSelect::rows(*o_state.selection);
  const uint64_t end = selected.first + std::min(selected.count, MOST);
  o_state.picked.erase(o_state.picked.begin(),
                       o_state.picked.lower_bound(selected.first));
  o_state.picked.erase(o_state.picked.lower_bound(end), o_state.picked.end());

  const uint64_t heldEnd = o_state.firstHeld + o_state.held.size();
  for (uint64_t row = std::max(selected.first, o_state.firstHeld);
       row < std::min(end, heldEnd); ++row) {
    if (!o_state.picked.contains(row)) {
      o_state.picked.emplace(
          row, CopyLine::of(
                   o_state.held[static_cast<size_t>(row - o_state.firstHeld)]));
    }
  }
}

RowsCopy SelectedLines::gather(const RowListState& i_state,
                               const ui::RowRange& i_rows) {
  RowsCopy copy;
  const uint64_t first = std::min(i_rows.first, i_state.rowCount);
  const uint64_t count = std::min(i_rows.count, i_state.rowCount - first);
  copy.cut = count > MOST;
  const uint64_t end = first + std::min(count, MOST);

  // Adds the rows from i_from up to i_to to those lacking.
  const auto lack = [&copy](const uint64_t i_from, const uint64_t i_to) {
    if (i_from < i_to) {
      copy.missing.push_back(
          RowSpan{i_from, static_cast<uint32_t>(i_to - i_from)});
    }
  };
  uint64_t next = first;
  for (auto line = i_state.picked.lower_bound(first);
       line != i_state.picked.end() && line->first < end; ++line) {
    lack(next, line->first);
    copy.lines.insert(*line);
    next = line->first + 1U;
  }
  lack(next, end);
  return copy;
}

}  // namespace iv::logcat
