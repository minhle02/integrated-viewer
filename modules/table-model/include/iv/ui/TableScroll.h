#pragma once

#include <cstdint>
#include <optional>

#include "iv/ui/RowHeights.h"
#include "iv/ui/TableTypes.h"

namespace iv::ui {

// The arithmetic of a table that scrolls by itself. Nothing is kept between
// calls and nothing is drawn.
//
// Rows can be taller than one line. Only the heights of rows near the view are
// asked for, so a scrollbar shows a position among the rows, and not among
// their heights. Without heights, every row has one line.
//
// Following: a view moved by the user to the last row follows it from then on,
// and one moved away from it stops. Where every row fits, moving changes
// nothing, so that a log still loading is not followed by accident.
class TableScroll {
 public:
  // Whether there are more rows than fit.
  static bool canScroll(const TableExtent& i_extent,
                        const RowHeights& i_heights = OneLineHeights());

  // As far down as the view goes: the last row at its bottom edge.
  static ScrollPosition end(const TableExtent& i_extent,
                            const RowHeights& i_heights = OneLineHeights());

  static bool isAtEnd(const ScrollPosition& i_position,
                      const TableExtent& i_extent,
                      const RowHeights& i_heights = OneLineHeights());

  // The state to show when the user does nothing: at the end while following,
  // otherwise where it was, brought back if rows are gone.
  static ScrollState settle(const ScrollState& i_state,
                            const TableExtent& i_extent,
                            const RowHeights& i_heights = OneLineHeights());

  // The user scrolls by a number of rows of one line, which need not be whole.
  // Negative is up.
  static ScrollState move(const ScrollState& i_state, const double i_rows,
                          const TableExtent& i_extent,
                          const RowHeights& i_heights = OneLineHeights());

  // The user goes to a position: the scrollbar, Home or End.
  static ScrollState moveTo(const ScrollState& i_state,
                            const ScrollPosition& i_position,
                            const TableExtent& i_extent,
                            const RowHeights& i_heights = OneLineHeights());

  // Whether the whole of a row is in view.
  static bool isInView(const ScrollPosition& i_position, const uint64_t i_row,
                       const TableExtent& i_extent,
                       const RowHeights& i_heights = OneLineHeights());

  // Moves as little as needed for the whole of a row to be in view. One taller
  // than the view has its top at the top.
  static ScrollState reveal(const ScrollState& i_state, const uint64_t i_row,
                            const TableExtent& i_extent,
                            const RowHeights& i_heights = OneLineHeights());

  // Puts a row in the middle, or as near to it as there are rows. One taller
  // than the view has its top at the top.
  static ScrollPosition center(const uint64_t i_row,
                               const TableExtent& i_extent,
                               const RowHeights& i_heights = OneLineHeights());

  // Brings a row into view, as go-to-line does: one out of view is put in the
  // middle, and one already in view is not moved. Following stops.
  static ScrollState jump(const ScrollState& i_state, const uint64_t i_row,
                          const TableExtent& i_extent,
                          const RowHeights& i_heights = OneLineHeights());

  // The rows in view, also those only partly.
  static RowRange visible(const ScrollPosition& i_position,
                          const TableExtent& i_extent,
                          const RowHeights& i_heights = OneLineHeights());

  // The row that is i_below the top of the view, in rows of one line. The
  // number of rows if it is past the last.
  static uint64_t rowAt(const ScrollPosition& i_top, const double i_below,
                        const TableExtent& i_extent,
                        const RowHeights& i_heights = OneLineHeights());

  // Nothing where there is no scrollbar, since every row fits. i_end is what
  // end() gives, or gave when a drag began.
  static std::optional<ScrollThumb> thumb(const ScrollPosition& i_position,
                                          const TableExtent& i_extent,
                                          const ScrollTrack& i_track,
                                          const ScrollPosition& i_end);
  static std::optional<ScrollThumb> thumb(const ScrollPosition& i_position,
                                          const TableExtent& i_extent,
                                          const ScrollTrack& i_track);

  // Where the view is when the thumb's top is dragged to i_thumbTop.
  static ScrollPosition atThumb(const double i_thumbTop,
                                const TableExtent& i_extent,
                                const ScrollTrack& i_track,
                                const ScrollPosition& i_end);
  static ScrollPosition atThumb(const double i_thumbTop,
                                const TableExtent& i_extent,
                                const ScrollTrack& i_track);
};

}  // namespace iv::ui
