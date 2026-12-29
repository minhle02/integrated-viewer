#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/rows/Highlighter.h"
#include "iv/logcat/app/rows/LogColumn.h"
#include "iv/logcat/app/rows/RowListState.h"
#include "iv/logcat/core/LogLineReconstructor.h"
#include "iv/logcat/ui/LogPainter.h"
#include "iv/ui/TableSource.h"

namespace iv::logcat {

// A list of rows as a table asks for it: only what the list holds, colored by
// the user's filters or else by level.
class RowSource final : public ui::TableSource {
 public:
  // What is given must outlive the source.
  RowSource(const RowListState& i_list,
            const std::span<const LogColumn> i_columns,
            const std::vector<FilterItem>& i_filters,
            const Highlighter& i_highlighter, LogPainter* const o_painter,
            const PaintPanel i_panel);

  uint64_t rowCount() const override;
  std::optional<ui::RowStyle> style(const uint64_t i_row) const override;
  ui::TableCell cell(const ui::CellId& i_cell) const override;
  // Runs no highlighter and no painter.
  std::optional<std::string_view> text(const ui::CellId& i_cell) const override;

 private:
  const RowListState& m_list;
  std::span<const LogColumn> m_columns;
  const std::vector<FilterItem>& m_filters;
  const Highlighter& m_highlighter;
  // What the last cell given points into.
  mutable std::string m_number;
  mutable std::vector<ui::TextSpan> m_spans;
  mutable std::vector<ui::TextPaint> m_paints;
  mutable std::string m_shown;  // the search line, to place the paints
  mutable ShownParts m_parts;

  // Null with no painter.
  LogPainter* m_painter;
  PaintPanel m_panel;

  // Fills m_paints with what is painted of a column of a row.
  void paintsOf(const Row& i_row, const RowPaint& i_paint,
                const LogColumn i_column, const size_t i_length) const;
};

}  // namespace iv::logcat
