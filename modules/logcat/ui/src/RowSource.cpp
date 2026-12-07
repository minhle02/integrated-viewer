#include "iv/logcat/ui/RowSource.h"

#include "iv/logcat/api/RowText.h"
#include "iv/logcat/app/filters/RowColor.h"
#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/core/LogLine.h"
#include "iv/logcat/ui/Format.h"
#include "iv/ui/Tokens.h"

namespace iv::logcat {

RowSource::RowSource(const RowListState& i_list,
                     const std::span<const LogColumn> i_columns,
                     const std::vector<FilterItem>& i_filters,
                     const Highlighter& i_highlighter)
    : m_list(i_list),
      m_columns(i_columns),
      m_filters(i_filters),
      m_highlighter(i_highlighter) {}

uint64_t RowSource::rowCount() const { return m_list.rowCount; }

std::optional<ui::RowStyle> RowSource::style(const uint64_t i_row) const {
  const Row* const row = RowList::at(m_list, i_row);
  if (row == nullptr) {
    return std::nullopt;
  }
  ui::RowStyle style;
  if (const auto color =
          RowColor::of(m_filters, RowList::marksAt(m_list, i_row))) {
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

ui::TableCell RowSource::cell(const ui::CellId& i_cell) const {
  const Row* const row = RowList::at(m_list, i_cell.row);
  if (row == nullptr || i_cell.column >= m_columns.size()) {
    return {};
  }
  const LogColumn column = m_columns[i_cell.column];
  m_highlighter.find(*row, column, m_spans);
  switch (column) {
    case LOG_COLUMN_TIME:
      return {RowText::time(*row), m_spans};
    case LOG_COLUMN_LINE:
      m_number = Format::count(row->lineNumber + 1U);
      return {m_number, {}};
    case LOG_COLUMN_PID:
      return {RowText::of(*row, row->pid), m_spans};
    case LOG_COLUMN_TID:
      return {RowText::of(*row, row->tid), m_spans};
    case LOG_COLUMN_LEVEL:
      return {RowText::of(*row, row->levelText), m_spans};
    case LOG_COLUMN_TAG:
      return {RowText::of(*row, row->tag), m_spans};
    case LOG_COLUMN_MESSAGE:
      return {RowText::of(*row, row->message), m_spans};
    default:
      return {};
  }
}

}  // namespace iv::logcat
