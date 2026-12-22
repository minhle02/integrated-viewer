#include "iv/ui/TableSelect.h"

#include <algorithm>
#include <utility>

namespace iv::ui {
namespace {

uint64_t endOf(const RowRange& i_range) {
  return i_range.first + i_range.count;
}

// The runs in row order, joined where they overlap or touch.
std::vector<RowRange> merged(std::vector<RowRange> i_runs) {
  std::ranges::sort(i_runs, {}, &RowRange::first);
  std::vector<RowRange> out;
  for (const RowRange& run : i_runs) {
    if (run.count == 0U) {
      continue;
    }
    if (!out.empty() && run.first <= endOf(out.back())) {
      const uint64_t end = std::max(endOf(out.back()), endOf(run));
      out.back().count = end - out.back().first;
    } else {
      out.push_back(run);
    }
  }
  return out;
}

// The runs without i_row.
std::vector<RowRange> without(const std::vector<RowRange>& i_runs,
                              const uint64_t i_row) {
  std::vector<RowRange> out;
  for (const RowRange& run : i_runs) {
    if (i_row < run.first || i_row >= endOf(run)) {
      out.push_back(run);
      continue;
    }
    if (i_row > run.first) {
      out.push_back({run.first, i_row - run.first});
    }
    if (i_row + 1U < endOf(run)) {
      out.push_back({i_row + 1U, endOf(run) - i_row - 1U});
    }
  }
  return out;
}

bool within(const RowRange& i_range, const uint64_t i_row) {
  return i_row >= i_range.first && i_row - i_range.first < i_range.count;
}

}  // namespace

TableSelection TableSelect::click(
    const std::optional<TableSelection>& i_selection, const uint64_t i_row,
    const bool i_extend) {
  if (i_extend && i_selection) {
    return {i_selection->anchor, i_row, i_selection->kept, true};
  }
  return {i_row, i_row};
}

std::optional<TableSelection> TableSelect::toggle(
    const std::optional<TableSelection>& i_selection, const uint64_t i_row,
    const bool i_extend) {
  if (!i_selection) {
    return TableSelection{i_row, i_row};
  }
  std::vector<RowRange> all = ranges(*i_selection);
  if (i_extend) {
    return TableSelection{i_selection->anchor, i_row, std::move(all), true};
  }
  if (contains(*i_selection, i_row)) {
    all = without(all, i_row);
    if (all.empty()) {
      return std::nullopt;
    }
    return TableSelection{i_row, i_row, std::move(all), false};
  }
  return TableSelection{i_row, i_row, std::move(all), true};
}

std::optional<TableSelection> TableSelect::dragTo(
    const std::optional<TableSelection>& i_selection, const uint64_t i_row) {
  if (!i_selection || !i_selection->running) {
    return i_selection;
  }
  TableSelection selection = *i_selection;
  selection.cursor = i_row;
  return selection;
}

std::optional<TableSelection> TableSelect::step(
    const std::optional<TableSelection>& i_selection, const SelectStep i_step,
    const bool i_extend, const TableExtent& i_extent) {
  const auto selection = clamp(i_selection, i_extent);
  if (!selection) {
    return std::nullopt;
  }
  uint64_t cursor = selection->cursor;
  if (i_step == SELECT_STEP_UP && cursor > 0U) {
    --cursor;
  } else if (i_step == SELECT_STEP_DOWN && cursor + 1U < i_extent.rowCount) {
    ++cursor;
  }
  return click(selection, cursor, i_extend);
}

RowRange TableSelect::run(const TableSelection& i_selection) {
  const auto [first, last] =
      std::minmax({i_selection.anchor, i_selection.cursor});
  return {first, last - first + 1U};
}

std::vector<RowRange> TableSelect::ranges(const TableSelection& i_selection) {
  if (!i_selection.running) {
    return i_selection.kept;
  }
  if (i_selection.kept.empty()) {
    return {run(i_selection)};
  }
  std::vector<RowRange> all = i_selection.kept;
  all.push_back(run(i_selection));
  return merged(std::move(all));
}

uint64_t TableSelect::count(const TableSelection& i_selection) {
  uint64_t total = 0U;
  for (const RowRange& range : ranges(i_selection)) {
    total += range.count;
  }
  return total;
}

bool TableSelect::contains(const TableSelection& i_selection,
                           const uint64_t i_row) {
  if (i_selection.running && within(run(i_selection), i_row)) {
    return true;
  }
  // The last kept run that starts at or before the row.
  const auto after =
      std::ranges::upper_bound(i_selection.kept, i_row, {}, &RowRange::first);
  return after != i_selection.kept.begin() && within(*(after - 1), i_row);
}

std::optional<TableSelection> TableSelect::clamp(
    const std::optional<TableSelection>& i_selection,
    const TableExtent& i_extent) {
  if (!i_selection || i_extent.rowCount == 0U) {
    return std::nullopt;
  }
  const uint64_t rowCount = i_extent.rowCount;
  TableSelection selection{std::min(i_selection->anchor, rowCount - 1U),
                           std::min(i_selection->cursor, rowCount - 1U),
                           {},
                           i_selection->running};
  for (const RowRange& run : i_selection->kept) {
    if (run.first < rowCount) {
      selection.kept.push_back(
          {run.first, std::min(endOf(run), rowCount) - run.first});
    }
  }
  if (!selection.running && selection.kept.empty()) {
    return std::nullopt;
  }
  return selection;
}

}  // namespace iv::ui
