#include "iv/ui/TableScroll.h"

#include <algorithm>
#include <cmath>

namespace iv::ui {
namespace {

// Far less than a pixel of a row, to allow for rounding.
constexpr double SLACK = 1e-6;

// A position as one number of rows. A double holds a row number exactly far
// beyond any log, with room for the part of a row.
double inRows(const ScrollPosition& i_position) {
  return static_cast<double>(i_position.row) + i_position.offset;
}

ScrollPosition fromRows(const double i_rows) {
  const double whole = std::floor(i_rows);
  return {static_cast<uint64_t>(whole), i_rows - whole};
}

// The furthest top edge, in rows.
double lastTop(const TableExtent& i_extent) {
  return std::max(
      0.0, static_cast<double>(i_extent.rowCount) - i_extent.visibleRows);
}

ScrollPosition bounded(const double i_top, const TableExtent& i_extent) {
  return fromRows(std::clamp(i_top, 0.0, lastTop(i_extent)));
}

double thumbHeight(const TableExtent& i_extent, const ScrollTrack& i_track) {
  const double shown =
      i_extent.visibleRows / static_cast<double>(i_extent.rowCount);
  return std::min(i_track.length,
                  std::max(i_track.minimumThumb, i_track.length * shown));
}

}  // namespace

bool TableScroll::canScroll(const TableExtent& i_extent) {
  return i_extent.visibleRows > 0.0 &&
         static_cast<double>(i_extent.rowCount) > i_extent.visibleRows;
}

ScrollPosition TableScroll::end(const TableExtent& i_extent) {
  return fromRows(lastTop(i_extent));
}

bool TableScroll::isAtEnd(const ScrollPosition& i_position,
                          const TableExtent& i_extent) {
  return inRows(i_position) >= lastTop(i_extent) - SLACK;
}

ScrollState TableScroll::settle(const ScrollState& i_state,
                                const TableExtent& i_extent) {
  const ScrollPosition position =
      i_state.following ? end(i_extent)
                        : bounded(inRows(i_state.position), i_extent);
  return {position, i_state.following};
}

ScrollState TableScroll::move(const ScrollState& i_state, const double i_rows,
                              const TableExtent& i_extent) {
  // From where the view is shown, which while following is the end.
  const double from = inRows(settle(i_state, i_extent).position);
  return moveTo(i_state, bounded(from + i_rows, i_extent), i_extent);
}

ScrollState TableScroll::moveTo(const ScrollState& i_state,
                                const ScrollPosition& i_position,
                                const TableExtent& i_extent) {
  const ScrollPosition position = bounded(inRows(i_position), i_extent);
  const bool following =
      canScroll(i_extent) ? isAtEnd(position, i_extent) : i_state.following;
  return {position, following};
}

ScrollState TableScroll::reveal(const ScrollState& i_state,
                                const uint64_t i_row,
                                const TableExtent& i_extent) {
  const double top = inRows(settle(i_state, i_extent).position);
  const double row = static_cast<double>(i_row);
  if (row < top) {
    return moveTo(i_state, fromRows(row), i_extent);
  }
  if (row + 1.0 > top + i_extent.visibleRows) {
    return moveTo(i_state, bounded(row + 1.0 - i_extent.visibleRows, i_extent),
                  i_extent);
  }
  return settle(i_state, i_extent);  // already in view
}

ScrollState TableScroll::jump(const ScrollState& i_state, const uint64_t i_row,
                              const TableExtent& i_extent) {
  const ScrollState shown = settle(i_state, i_extent);
  if (i_extent.rowCount == 0U) {
    return {shown.position, false};
  }
  const double row =
      static_cast<double>(std::min(i_row, i_extent.rowCount - 1U));
  const double top = inRows(shown.position);
  const bool inView = row >= top && row + 1.0 <= top + i_extent.visibleRows;
  const ScrollPosition position =
      inView ? shown.position
             : bounded(row + 0.5 - i_extent.visibleRows / 2.0, i_extent);
  return {position, false};
}

RowRange TableScroll::visible(const ScrollPosition& i_position,
                              const TableExtent& i_extent) {
  if (i_position.row >= i_extent.rowCount || i_extent.visibleRows <= 0.0) {
    return {};
  }
  const double bottom = inRows(i_position) + i_extent.visibleRows;
  const uint64_t last = std::min(
      i_extent.rowCount, static_cast<uint64_t>(std::ceil(bottom - SLACK)));
  return {i_position.row, last - i_position.row};
}

std::optional<ScrollThumb> TableScroll::thumb(const ScrollPosition& i_position,
                                              const TableExtent& i_extent,
                                              const ScrollTrack& i_track) {
  if (!canScroll(i_extent)) {
    return std::nullopt;
  }
  const double height = thumbHeight(i_extent, i_track);
  const double part =
      std::clamp(inRows(i_position) / lastTop(i_extent), 0.0, 1.0);
  return ScrollThumb{(i_track.length - height) * part, height};
}

ScrollPosition TableScroll::atThumb(const double i_thumbTop,
                                    const TableExtent& i_extent,
                                    const ScrollTrack& i_track) {
  if (!canScroll(i_extent)) {
    return {};
  }
  // How far the thumb can move. None where the track is shorter than it.
  const double travel = i_track.length - thumbHeight(i_extent, i_track);
  if (travel <= 0.0) {
    return {};
  }
  const double part = std::clamp(i_thumbTop / travel, 0.0, 1.0);
  return bounded(part * lastTop(i_extent), i_extent);
}

}  // namespace iv::ui
