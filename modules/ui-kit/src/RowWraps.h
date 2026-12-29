#pragma once

// Private to the kit: how tall the rows of a table are in one frame, and where
// their text goes on to the next line.

#include <cstdint>
#include <span>
#include <unordered_map>
#include <vector>

#include "iv/ui/Fonts.h"
#include "iv/ui/RowHeights.h"
#include "iv/ui/RowStyle.h"
#include "iv/ui/TableSource.h"

namespace iv::ui {

// The column that wraps, and the room it has.
struct WrapSpec {
  uint32_t column = 0U;
  FontRef font;
  float width = 0.0F;
  uint32_t maxLines = 1U;
};

struct WrappedText {
  std::span<const TextSpan> lines;
  bool cut = false;  // text was left out after the last line
};

// Made anew for each frame. It wraps a row when first asked for it, and keeps
// that until the frame ends.
class RowWraps final : public RowHeights {
 public:
  RowWraps(const TableSource& i_source, const WrapSpec& i_spec);

  // Whether rows can have more than one line. If not, no text is measured.
  bool wraps() const { return m_spec.maxLines > 1U; }

  double of(const uint64_t i_row) const override;

  // The lines of the column that wraps. One empty line for a row that has not
  // arrived. Valid until a row not asked for before is.
  WrappedText lines(const uint64_t i_row) const;

 private:
  // The lines of a row, as a part of m_lines.
  struct Kept {
    size_t first = 0U;
    size_t count = 0U;
    bool cut = false;
  };

  const Kept& kept(const uint64_t i_row) const;

  const TableSource& m_source;
  WrapSpec m_spec;
  mutable std::unordered_map<uint64_t, Kept> m_rows;
  mutable std::vector<TextSpan> m_lines;
};

}  // namespace iv::ui
