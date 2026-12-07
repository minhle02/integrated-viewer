#pragma once

// What a table asks for. The kit knows nothing of what the rows are.

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "iv/ui/Tokens.h"

namespace iv::ui {

enum TextAlign : uint8_t {
  TEXT_ALIGN_LEFT = 0,
  TEXT_ALIGN_RIGHT,
  TEXT_ALIGN_MAX,
};

struct TableColumn {
  std::string_view title;
  // In logical units. 0 takes what the other columns leave.
  float width = 0.0F;
  TextAlign align = TEXT_ALIGN_LEFT;
  // Drawn dim, such as a time, unless the whole row is marked.
  bool secondary = false;
  bool strong = false;
};

// How a row is colored.
struct RowStyle {
  // Colors the row. Without it the text has the usual color.
  std::optional<MarkColor> mark;
  // The mark colors the secondary columns too, as a filter's does.
  bool wholeRow = false;
  // A row of little importance, drawn dim. A mark takes its place.
  bool dim = false;
  // A row apart from the others, drawn fainter than dim in every column. A
  // mark takes its place.
  bool faint = false;
};

// Which cell: named fields, so that row and column cannot be swapped.
struct CellId {
  uint64_t row = 0U;
  uint32_t column = 0U;
};

// A part of a cell's text, in bytes, from the start of a character to the end
// of one.
struct TextSpan {
  uint32_t offset = 0U;
  uint32_t length = 0U;
};

struct TableCell {
  // UTF-8. It and the highlights need only stay until the source is next asked.
  std::string_view text;
  // Parts to highlight, such as what a search found: in order, not overlapping.
  std::span<const TextSpan> highlights;
};

// The rows of a table. It answers at once, from memory: it never reads a disk
// or waits.
class TableSource {
 public:
  TableSource() = default;
  virtual ~TableSource() = default;
  TableSource(const TableSource&) = delete;
  TableSource& operator=(const TableSource&) = delete;
  TableSource(TableSource&&) = delete;
  TableSource& operator=(TableSource&&) = delete;

  virtual uint64_t rowCount() const = 0;
  // Empty if the row has not arrived yet: it is drawn as a placeholder.
  virtual std::optional<RowStyle> style(const uint64_t i_row) const = 0;
  // One cell of a row that has arrived.
  virtual TableCell cell(const CellId& i_cell) const = 0;
};

}  // namespace iv::ui
