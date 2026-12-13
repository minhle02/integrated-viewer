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
            const Highlighter& i_highlighter);

  uint64_t rowCount() const override;
  std::optional<ui::RowStyle> style(const uint64_t i_row) const override;
  ui::TableCell cell(const ui::CellId& i_cell) const override;

 private:
  const RowListState& m_list;
  std::span<const LogColumn> m_columns;
  const std::vector<FilterItem>& m_filters;
  const Highlighter& m_highlighter;
  // What the last cell given points into.
  mutable std::string m_number;
  mutable std::vector<ui::TextSpan> m_spans;
};

}  // namespace iv::logcat
