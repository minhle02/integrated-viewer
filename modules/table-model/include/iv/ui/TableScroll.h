#pragma once

#include <cstdint>
#include <optional>

#include "iv/ui/TableTypes.h"

namespace iv::ui {

// The arithmetic of a table that scrolls by itself. Nothing is kept between
// calls and nothing is drawn.
//
// Following: a view moved by the user to the last row follows it from then on,
// and one moved away from it stops. Where every row fits, moving changes
// nothing, so that a log still loading is not followed by accident.
class TableScroll {
 public:
  // Whether there are more rows than fit.
  static bool canScroll(const TableExtent& i_extent);

  // As far down as the view goes: the last row at its bottom edge.
  static ScrollPosition end(const TableExtent& i_extent);

  static bool isAtEnd(const ScrollPosition& i_position,
                      const TableExtent& i_extent);

  // The state to show when the user does nothing: at the end while following,
  // otherwise where it was, brought back if rows are gone.
  static ScrollState settle(const ScrollState& i_state,
                            const TableExtent& i_extent);

  // The user scrolls by a number of rows, which need not be whole. Negative is
  // up.
  static ScrollState move(const ScrollState& i_state, const double i_rows,
                          const TableExtent& i_extent);

  // The user goes to a position: the scrollbar, Home or End.
  static ScrollState moveTo(const ScrollState& i_state,
                            const ScrollPosition& i_position,
                            const TableExtent& i_extent);

  // Moves as little as needed for the whole of a row to be in view.
  static ScrollState reveal(const ScrollState& i_state, const uint64_t i_row,
                            const TableExtent& i_extent);

  // Brings a row into view, as go-to-line does: one out of view is put in the
  // middle, and one already in view is not moved. Following stops.
  static ScrollState jump(const ScrollState& i_state, const uint64_t i_row,
                          const TableExtent& i_extent);

  // The rows in view, also those only partly.
  static RowRange visible(const ScrollPosition& i_position,
                          const TableExtent& i_extent);

  // Nothing where there is no scrollbar, since every row fits.
  static std::optional<ScrollThumb> thumb(const ScrollPosition& i_position,
                                          const TableExtent& i_extent,
                                          const ScrollTrack& i_track);

  // Where the view is when the thumb's top is dragged to i_thumbTop.
  static ScrollPosition atThumb(const double i_thumbTop,
                                const TableExtent& i_extent,
                                const ScrollTrack& i_track);
};

}  // namespace iv::ui
