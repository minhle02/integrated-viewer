#include "iv/logcat/ui/RowSource.h"

#include "iv/logcat/api/RowText.h"
#include "iv/logcat/app/rows/RowCells.h"
#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/app/rows/RowStyles.h"
#include "iv/logcat/ui/Format.h"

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
  return RowStyles::of(m_list, m_filters, i_row);
}

ui::TableCell RowSource::cell(const ui::CellId& i_cell) const {
  const Row* const row = RowList::at(m_list, i_cell.row);
  if (row == nullptr || i_cell.column >= m_columns.size()) {
    return {};
  }
  const LogColumn column = m_columns[i_cell.column];
  m_highlighter.find(*row, column, m_spans);
  if (column == LOG_COLUMN_LINE) {
    m_number = Format::count(row->lineNumber + 1U);
    return {m_number, {}};
  }
  const std::optional<TextRange> range = RowCells::range(*row, column);
  if (!range) {
    return {};
  }
  return {RowText::of(*row, *range), m_spans};
}

}  // namespace iv::logcat
