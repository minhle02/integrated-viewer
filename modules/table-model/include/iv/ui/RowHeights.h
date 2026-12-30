#pragma once

#include <cstdint>

namespace iv::ui {

// How tall the rows of a table are, for TableScroll. The unit is a row with one
// line of text, as in TableExtent::visibleRows.
class RowHeights {
 public:
  RowHeights() = default;
  virtual ~RowHeights() = default;
  RowHeights(const RowHeights&) = delete;
  RowHeights& operator=(const RowHeights&) = delete;
  RowHeights(RowHeights&&) = delete;
  RowHeights& operator=(RowHeights&&) = delete;

  // Never less than 1. A row whose text is not here yet is 1.
  virtual double of(const uint64_t i_row) const = 0;
};

// Every row has one line of text.
class OneLineHeights final : public RowHeights {
 public:
  double of(const uint64_t /*i_row*/) const override { return 1.0; }
};

}  // namespace iv::ui
