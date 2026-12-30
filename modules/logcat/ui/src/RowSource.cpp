#include "iv/logcat/ui/RowSource.h"

#include <algorithm>

#include "iv/logcat/api/RowText.h"
#include "iv/logcat/app/rows/RowCells.h"
#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/app/rows/RowStyles.h"
#include "iv/logcat/ui/Format.h"

namespace iv::logcat {

namespace {

// The part of the search line that a column shows.
std::optional<ShownField> shownFieldOf(const LogColumn i_column) {
  switch (i_column) {
    case LOG_COLUMN_TIME:
      return SHOWN_FIELD_TIME;
    case LOG_COLUMN_PID:
      return SHOWN_FIELD_PID;
    case LOG_COLUMN_TID:
      return SHOWN_FIELD_TID;
    case LOG_COLUMN_LEVEL:
      return SHOWN_FIELD_LEVEL;
    case LOG_COLUMN_TAG:
      return SHOWN_FIELD_TAG;
    case LOG_COLUMN_MESSAGE:
      return SHOWN_FIELD_MESSAGE;
    default:
      return std::nullopt;
  }
}

}  // namespace

RowSource::RowSource(const RowListState& i_list,
                     const std::span<const LogColumn> i_columns,
                     const std::vector<FilterItem>& i_filters,
                     const Highlighter& i_highlighter,
                     LogPainter* const o_painter, const PaintPanel i_panel)
    : m_list(i_list),
      m_columns(i_columns),
      m_filters(i_filters),
      m_highlighter(i_highlighter),
      m_painter(o_painter),
      m_panel(i_panel) {}

uint64_t RowSource::rowCount() const { return m_list.rowCount; }

std::optional<ui::RowStyle> RowSource::style(const uint64_t i_row) const {
  std::optional<ui::RowStyle> style = RowStyles::of(m_list, m_filters, i_row);
  if (style && m_painter != nullptr) {
    if (const Row* const row = RowList::at(m_list, i_row)) {
      if (const auto look = m_painter->row(*row, m_panel).row) {
        style->look = look;
      }
    }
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
  m_paints.clear();
  const RowPaint* const paint =
      m_painter != nullptr ? &m_painter->row(*row, m_panel) : nullptr;
  // A row painted as a whole shows no highlight: its paint is over them.
  if (paint != nullptr && paint->row) {
    m_spans.clear();
  }
  if (column == LOG_COLUMN_LINE) {
    m_number = Format::count(row->lineNumber + 1U);
    return {m_number, {}};
  }
  const std::optional<TextRange> range = RowCells::range(*row, column);
  if (!range) {
    return {};
  }
  if (paint != nullptr && !paint->spans.empty()) {
    paintsOf(*row, *paint, column, range->length);
  }
  return {RowText::of(*row, *range), m_spans, m_paints};
}

std::optional<std::string_view> RowSource::text(
    const ui::CellId& i_cell) const {
  const Row* const row = RowList::at(m_list, i_cell.row);
  if (row == nullptr || i_cell.column >= m_columns.size()) {
    return std::nullopt;
  }
  const LogColumn column = m_columns[i_cell.column];
  if (column == LOG_COLUMN_LINE) {
    m_number = Format::count(row->lineNumber + 1U);
    return m_number;
  }
  const std::optional<TextRange> range = RowCells::range(*row, column);
  return range ? RowText::of(*row, *range) : std::string_view();
}

void RowSource::paintsOf(const Row& i_row, const RowPaint& i_paint,
                         const LogColumn i_column,
                         const size_t i_length) const {
  const std::optional<ShownField> field = shownFieldOf(i_column);
  if (!field) {
    return;
  }
  LogLineReconstructor::build(RowText::logLine(i_row), m_shown, &m_parts);
  const ShownParts::Part part = m_parts.parts.at(*field);
  for (const ui::TextPaint& paint : i_paint.spans) {
    const size_t from = std::max<size_t>(paint.span.offset, part.offset);
    const size_t to =
        std::min<size_t>({size_t{paint.span.offset} + paint.span.length,
                          part.offset + part.length, part.offset + i_length});
    if (from < to) {
      m_paints.push_back({{static_cast<uint32_t>(from - part.offset),
                           static_cast<uint32_t>(to - from)},
                          paint.look});
    }
  }
}

}  // namespace iv::logcat
