#include "iv/ui/TableScroll.h"

#include <algorithm>
#include <cmath>

namespace iv::ui {
namespace {

// Far less than a pixel of a row, to allow for rounding.
constexpr double SLACK = 1e-6;

// A move past this many rows takes the rest as rows of one line. Only the rows
// near the view have heights to ask for, and there are fewer of them.
constexpr uint64_t MOST_WALKED = 10'000U;

// A position as one number of rows, which orders positions whatever the heights
// are. A double holds a row number exactly far beyond any log, with room for
// the part of a row.
double inRows(const ScrollPosition& i_position) {
  return static_cast<double>(i_position.row) + i_position.offset;
}

ScrollPosition fromRows(const double i_rows) {
  const double whole = std::floor(i_rows);
  return {static_cast<uint64_t>(whole), i_rows - whole};
}

// The position i_rows further down, which may be past the last row.
ScrollPosition down(const ScrollPosition& i_from, const double i_rows,
                    const TableExtent& i_extent, const RowHeights& i_heights) {
  ScrollPosition at = i_from;
  double left = i_rows;
  for (uint64_t walked = 0U; at.row < i_extent.rowCount; ++walked) {
    if (walked == MOST_WALKED) {
      return fromRows(
          std::min(inRows(at) + left, static_cast<double>(i_extent.rowCount)));
    }
    const double height = i_heights.of(at.row);
    const double offset = at.offset + left / height;
    if (offset < 1.0) {
      return {at.row, offset};
    }
    left = std::max(0.0, left - height * (1.0 - at.offset));
    at = {at.row + 1U, 0.0};
  }
  return at;
}

// The position i_rows further up, or the first row.
ScrollPosition up(const ScrollPosition& i_from, const double i_rows,
                  const RowHeights& i_heights) {
  ScrollPosition at = i_from;
  double left = i_rows;
  if (at.offset > 0.0) {
    const double height = i_heights.of(at.row);
    if (left <= at.offset * height) {
      return {at.row, std::max(0.0, at.offset - left / height)};
    }
    left -= at.offset * height;
    at.offset = 0.0;
  }
  for (uint64_t walked = 0U; at.row > 0U && left > 0.0; ++walked) {
    if (walked == MOST_WALKED) {
      return fromRows(std::max(0.0, inRows(at) - left));
    }
    const double height = i_heights.of(at.row - 1U);
    --at.row;
    if (left <= height) {
      return {at.row, 1.0 - left / height};
    }
    left -= height;
  }
  return at;
}

// No further than the end.
ScrollPosition bounded(const ScrollPosition& i_position,
                       const TableExtent& i_extent,
                       const RowHeights& i_heights) {
  // No row is less than 1, so with this many below, the end is further down.
  if (static_cast<double>(i_extent.rowCount) - inRows(i_position) >=
      i_extent.visibleRows) {
    return i_position;
  }
  const ScrollPosition last = TableScroll::end(i_extent, i_heights);
  return inRows(i_position) < inRows(last) ? i_position : last;
}

double thumbHeight(const TableExtent& i_extent, const ScrollTrack& i_track) {
  const double shown =
      i_extent.visibleRows / static_cast<double>(i_extent.rowCount);
  return std::min(i_track.length,
                  std::max(i_track.minimumThumb, i_track.length * shown));
}

// Whether there is a scrollbar, with the end at i_end.
bool hasThumb(const TableExtent& i_extent, const ScrollPosition& i_end) {
  return i_extent.visibleRows > 0.0 && inRows(i_end) > 0.0;
}

}  // namespace

bool TableScroll::canScroll(const TableExtent& i_extent,
                            const RowHeights& i_heights) {
  return hasThumb(i_extent, end(i_extent, i_heights));
}

ScrollPosition TableScroll::end(const TableExtent& i_extent,
                                const RowHeights& i_heights) {
  double room = i_extent.visibleRows;
  for (uint64_t row = i_extent.rowCount; row > 0U; --row) {
    if (room <= SLACK) {
      return {row, 0.0};
    }
    const double height = i_heights.of(row - 1U);
    if (height > room + SLACK) {
      return {row - 1U, (height - room) / height};
    }
    room -= height;
  }
  return {};
}

bool TableScroll::isAtEnd(const ScrollPosition& i_position,
                          const TableExtent& i_extent,
                          const RowHeights& i_heights) {
  return inRows(i_position) >= inRows(end(i_extent, i_heights)) - SLACK;
}

ScrollState TableScroll::settle(const ScrollState& i_state,
                                const TableExtent& i_extent,
                                const RowHeights& i_heights) {
  const ScrollPosition position =
      i_state.following ? end(i_extent, i_heights)
                        : bounded(i_state.position, i_extent, i_heights);
  return {position, i_state.following};
}

ScrollState TableScroll::move(const ScrollState& i_state, const double i_rows,
                              const TableExtent& i_extent,
                              const RowHeights& i_heights) {
  // From where the view is shown, which while following is the end.
  const ScrollPosition from = settle(i_state, i_extent, i_heights).position;
  return moveTo(i_state,
                i_rows < 0.0 ? up(from, -i_rows, i_heights)
                             : down(from, i_rows, i_extent, i_heights),
                i_extent, i_heights);
}

ScrollState TableScroll::moveTo(const ScrollState& i_state,
                                const ScrollPosition& i_position,
                                const TableExtent& i_extent,
                                const RowHeights& i_heights) {
  const ScrollPosition position = bounded(i_position, i_extent, i_heights);
  const bool following = canScroll(i_extent, i_heights)
                             ? isAtEnd(position, i_extent, i_heights)
                             : i_state.following;
  return {position, following};
}

bool TableScroll::isInView(const ScrollPosition& i_position,
                           const uint64_t i_row, const TableExtent& i_extent,
                           const RowHeights& i_heights) {
  if (static_cast<double>(i_row) < inRows(i_position)) {
    return false;
  }
  // From the top of the view to the top of a row, and then to its bottom.
  double below = -i_position.offset * i_heights.of(i_position.row);
  for (uint64_t row = i_position.row; row <= i_row; ++row) {
    below += i_heights.of(row);
    if (below > i_extent.visibleRows + SLACK) {
      return false;
    }
  }
  return true;
}

ScrollState TableScroll::reveal(const ScrollState& i_state,
                                const uint64_t i_row,
                                const TableExtent& i_extent,
                                const RowHeights& i_heights) {
  const ScrollState shown = settle(i_state, i_extent, i_heights);
  if (isInView(shown.position, i_row, i_extent, i_heights)) {
    return shown;
  }
  if (static_cast<double>(i_row) < inRows(shown.position)) {
    return moveTo(i_state, {i_row, 0.0}, i_extent, i_heights);
  }
  // With the row at the bottom edge, as if it were the last.
  const ScrollPosition bottom =
      end({i_row + 1U, i_extent.visibleRows}, i_heights);
  const bool taller = i_heights.of(i_row) > i_extent.visibleRows;
  return moveTo(i_state, taller ? ScrollPosition{i_row, 0.0} : bottom, i_extent,
                i_heights);
}

ScrollPosition TableScroll::center(const uint64_t i_row,
                                   const TableExtent& i_extent,
                                   const RowHeights& i_heights) {
  if (i_extent.rowCount == 0U) {
    return {};
  }
  const uint64_t row = std::min(i_row, i_extent.rowCount - 1U);
  const double above = (i_extent.visibleRows - i_heights.of(row)) / 2.0;
  return bounded(up({row, 0.0}, std::max(0.0, above), i_heights), i_extent,
                 i_heights);
}

ScrollState TableScroll::jump(const ScrollState& i_state, const uint64_t i_row,
                              const TableExtent& i_extent,
                              const RowHeights& i_heights) {
  const ScrollState shown = settle(i_state, i_extent, i_heights);
  if (i_extent.rowCount == 0U) {
    return {shown.position, false};
  }
  const uint64_t row = std::min(i_row, i_extent.rowCount - 1U);
  const bool stays = isInView(shown.position, row, i_extent, i_heights);
  return {stays ? shown.position : center(row, i_extent, i_heights), false};
}

RowRange TableScroll::visible(const ScrollPosition& i_position,
                              const TableExtent& i_extent,
                              const RowHeights& i_heights) {
  if (i_position.row >= i_extent.rowCount || i_extent.visibleRows <= 0.0) {
    return {};
  }
  double filled = i_heights.of(i_position.row) * (1.0 - i_position.offset);
  uint64_t next = i_position.row + 1U;
  while (next < i_extent.rowCount && filled < i_extent.visibleRows - SLACK) {
    filled += i_heights.of(next);
    ++next;
  }
  return {i_position.row, next - i_position.row};
}

uint64_t TableScroll::rowAt(const ScrollPosition& i_top, const double i_below,
                            const TableExtent& i_extent,
                            const RowHeights& i_heights) {
  return down(i_top, std::max(0.0, i_below), i_extent, i_heights).row;
}

std::optional<ScrollThumb> TableScroll::thumb(const ScrollPosition& i_position,
                                              const TableExtent& i_extent,
                                              const ScrollTrack& i_track,
                                              const ScrollPosition& i_end) {
  if (!hasThumb(i_extent, i_end)) {
    return std::nullopt;
  }
  const double height = thumbHeight(i_extent, i_track);
  const double part = std::clamp(inRows(i_position) / inRows(i_end), 0.0, 1.0);
  return ScrollThumb{(i_track.length - height) * part, height};
}

std::optional<ScrollThumb> TableScroll::thumb(const ScrollPosition& i_position,
                                              const TableExtent& i_extent,
                                              const ScrollTrack& i_track) {
  return thumb(i_position, i_extent, i_track, end(i_extent));
}

ScrollPosition TableScroll::atThumb(const double i_thumbTop,
                                    const TableExtent& i_extent,
                                    const ScrollTrack& i_track,
                                    const ScrollPosition& i_end) {
  if (!hasThumb(i_extent, i_end)) {
    return {};
  }
  // How far the thumb can move. None where the track is shorter than it.
  const double travel = i_track.length - thumbHeight(i_extent, i_track);
  if (travel <= 0.0) {
    return {};
  }
  const double part = std::clamp(i_thumbTop / travel, 0.0, 1.0);
  return part < 1.0 ? fromRows(part * inRows(i_end)) : i_end;
}

ScrollPosition TableScroll::atThumb(const double i_thumbTop,
                                    const TableExtent& i_extent,
                                    const ScrollTrack& i_track) {
  return atThumb(i_thumbTop, i_extent, i_track, end(i_extent));
}

}  // namespace iv::ui
