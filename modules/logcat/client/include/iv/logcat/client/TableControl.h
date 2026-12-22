#pragma once

#include <cstdint>
#include <optional>
#include <variant>

#include "iv/logcat/app/rows/RowListMsg.h"
#include "iv/logcat/app/rows/RowListState.h"
#include "iv/ui/TableTypes.h"

// What a user does to a table of rows, and what becomes of it.

namespace iv::logcat {

// How many rows fit, which need not be whole, and the scrollbar's track.
struct TableResized {
  double visibleRows = 0.0;
  ui::ScrollTrack track;
};
// By rows, negative for up.
struct TableScrolled {
  double rows = 0.0;
};
struct TablePaged {
  bool up = false;
};
struct TableToEnd {
  bool bottom = false;
};
// The thumb's top is dragged to here, or the track is pressed.
struct ThumbDragged {
  double top = 0.0;
};
struct ThumbReleased {};
// A click, with Shift if extend.
struct RowPressed {
  uint64_t row = 0U;
  bool extend = false;  // Shift
  bool toggle = false;  // Ctrl, or ⌘ on macOS
};
// The mouse is dragged to a row from the one pressed.
struct RowDragged {
  uint64_t row = 0U;
};
// A right-click.
struct RowMenuOpened {
  uint64_t row = 0U;
};
// An arrow key.
struct SelectionStepped {
  bool up = false;
  bool extend = false;
};
using TableGesture =
    std::variant<TableResized, TableScrolled, TablePaged, TableToEnd,
                 ThumbDragged, ThumbReleased, RowPressed, RowDragged,
                 RowMenuOpened, SelectionStepped>;

struct TableOutcome {
  // Where the user is now, if that is news to the list.
  std::optional<RowsReported> report;
  std::optional<uint64_t> pressed;  // a row clicked without Shift or Ctrl
};

// The scrolling and selection of one table, for a UI that only draws: what
// VirtualTable and RowTable do for Dear ImGui, with the same arithmetic. It
// keeps what the app does not: how many rows fit, the scrollbar's track, and a
// drag of its thumb.
class TableControl {
 public:
  TableOutcome apply(const RowListState& i_list, const TableGesture& i_gesture);

  // As a drawn table does each frame, without the user: stay at the end while
  // following, make a jump asked for, and stay within the rows. Nothing until
  // the table's size is known, or if the list knows where the view is.
  std::optional<RowsReported> settle(const RowListState& i_list) const;

  // The scrollbar's thumb, or nothing where there is none.
  std::optional<ui::ScrollThumb> thumb(const RowListState& i_list) const;

 private:
  double m_visibleRows = 0.0;  // 0 until told
  ui::ScrollTrack m_track;
  // The rows there were when the thumb was taken: the scrollbar keeps to them
  // until it is let go.
  std::optional<ui::TableExtent> m_drag;
};

}  // namespace iv::logcat
