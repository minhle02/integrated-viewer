#include "iv/logcat/app/rows/SelectedLines.h"

#include <algorithm>
#include <cstdint>
#include <limits>
#include <map>
#include <utility>
#include <vector>

#include "iv/logcat/api/Request.h"
#include "iv/ui/TableSelect.h"

namespace iv::logcat {
namespace {

// The first MOST rows of the runs, within the rows there are.
std::vector<ui::RowRange> taken(const std::span<const ui::RowRange> i_runs,
                                const uint64_t i_rowCount) {
  std::vector<ui::RowRange> out;
  uint64_t left = SelectedLines::MOST;
  for (const ui::RowRange& run : i_runs) {
    if (left == 0U || run.first >= i_rowCount) {
      break;
    }
    const uint64_t count = std::min({run.count, i_rowCount - run.first, left});
    out.push_back({run.first, count});
    left -= count;
  }
  return out;
}

}  // namespace

void SelectedLines::keep(RowListState& o_state) {
  if (!o_state.selection) {
    o_state.picked.clear();
    return;
  }
  // The rows already kept that are still selected, and the held ones.
  std::map<uint64_t, Row> picked;
  const uint64_t heldEnd = o_state.firstHeld + o_state.held.size();
  const std::vector<ui::RowRange> selected =
      ui::TableSelect::ranges(*o_state.selection);
  std::vector<ui::RowRange> runs =
      taken(selected, std::numeric_limits<uint64_t>::max());
  // The last line says where the selection ends in time, however long it is.
  if (!selected.empty()) {
    const uint64_t last = selected.back().first + selected.back().count - 1U;
    if (runs.back().first + runs.back().count <= last) {
      runs.push_back({last, 1U});
    }
  }
  for (const ui::RowRange& run : runs) {
    const uint64_t end = run.first + run.count;
    for (auto line = o_state.picked.lower_bound(run.first);
         line != o_state.picked.end() && line->first < end;) {
      picked.insert(o_state.picked.extract(line++));
    }
    for (uint64_t row = std::max(run.first, o_state.firstHeld);
         row < std::min(end, heldEnd); ++row) {
      picked.try_emplace(
          row, o_state.held[static_cast<size_t>(row - o_state.firstHeld)]);
    }
  }
  o_state.picked = std::move(picked);
}

const Row* SelectedLines::at(const RowListState& i_state,
                             const uint64_t i_row) {
  const auto line = i_state.picked.find(i_row);
  return line == i_state.picked.end() ? nullptr : &line->second;
}

RowsCopy SelectedLines::gather(const RowListState& i_state,
                               const std::span<const ui::RowRange> i_rows,
                               const CopyAs i_as) {
  RowsCopy copy;
  copy.as = i_as;
  uint64_t selected = 0U;
  for (const ui::RowRange& run : i_rows) {
    if (run.first < i_state.rowCount) {
      selected += std::min(run.count, i_state.rowCount - run.first);
    }
  }
  copy.cut = selected > MOST;

  // Adds the rows from i_from up to i_to to those lacking.
  const auto lack = [&copy](const uint64_t i_from, const uint64_t i_to) {
    if (i_from < i_to) {
      copy.missing.push_back(
          RowSpan{i_from, static_cast<uint32_t>(i_to - i_from)});
    }
  };
  for (const ui::RowRange& run : taken(i_rows, i_state.rowCount)) {
    const uint64_t end = run.first + run.count;
    uint64_t next = run.first;
    for (auto line = i_state.picked.lower_bound(run.first);
         line != i_state.picked.end() && line->first < end; ++line) {
      lack(next, line->first);
      copy.rows.insert(*line);
      next = line->first + 1U;
    }
    lack(next, end);
  }
  return copy;
}

}  // namespace iv::logcat
