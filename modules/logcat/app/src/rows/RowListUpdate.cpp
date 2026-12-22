#include "iv/logcat/app/rows/RowListUpdate.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/app/rows/SelectedLines.h"

namespace iv::logcat {
namespace {

using Outs = std::vector<RowListOut>;

// A screen and a screen on each side of it must fit in one fetch, of which the
// engine takes 10,000 rows at most. A view is taken to be no taller than this,
// or its rows would be asked for again and again.
constexpr uint64_t TALLEST_VIEW = 3000U;

// The fewest rows asked for at a new end while following. A list shorter than
// the screen does not say how tall the screen is.
constexpr uint64_t FEWEST_AT_END = 128U;

// Less than this, in rows, is rounding and not the user scrolling.
constexpr double STILL = 0.01;

// The part of a range that is within a count of rows.
ui::RowRange within(const ui::RowRange& i_range, const uint64_t i_rowCount) {
  const uint64_t first = std::min(i_range.first, i_rowCount);
  return {first, std::min(i_range.count, i_rowCount - first)};
}

// A range and some rows more on each side of it.
ui::RowRange around(const ui::RowRange& i_range, const uint64_t i_more,
                    const uint64_t i_rowCount) {
  const uint64_t first = i_range.first - std::min(i_more, i_range.first);
  const uint64_t end =
      std::min(i_rowCount, i_range.first + i_range.count + i_more);
  return {first, end - first};
}

bool covers(const ui::RowRange& i_outer, const ui::RowRange& i_inner) {
  return i_inner.first >= i_outer.first &&
         i_inner.first + i_inner.count <= i_outer.first + i_outer.count;
}

ui::RowRange heldRows(const RowListState& i_state) {
  return {i_state.firstHeld, i_state.held.size()};
}

bool isAsked(const RowListState& i_state, const ui::RowRange& i_range) {
  return i_state.pending && covers(i_state.pending->rows, i_range);
}

void ask(const ui::RowRange& i_range, RowListState& o_state, Outs& o_out) {
  const uint64_t ticket = ++o_state.lastTicket;
  o_state.pending = PendingFetch{ticket, i_range};
  o_out.emplace_back(
      RowsWanted{i_range.first, static_cast<uint32_t>(i_range.count), ticket});
}

bool moved(const ui::ScrollState& i_from, const ui::ScrollState& i_to) {
  const double rows = (static_cast<double>(i_to.position.row) -
                       static_cast<double>(i_from.position.row)) +
                      (i_to.position.offset - i_from.position.offset);
  return std::abs(rows) > STILL || i_from.following != i_to.following;
}

bool same(const std::optional<ui::TableSelection>& i_left,
          const std::optional<ui::TableSelection>& i_right) {
  if (!i_left || !i_right) {
    return i_left.has_value() == i_right.has_value();
  }
  return i_left->anchor == i_right->anchor && i_left->cursor == i_right->cursor;
}

// Drops the rows, which no longer are what their numbers say.
void forgetRows(RowListState& o_state) {
  o_state.held.clear();
  o_state.marks.clear();
  o_state.firstHeld = 0U;
  o_state.pending.reset();
  o_state.selection.reset();
  o_state.jumpTo.reset();
  o_state.ahead.reset();
}

// Counts every row heard of, whether or not it is here to be drawn.
void catchUp(RowListState& o_state) {
  o_state.rowCount = o_state.ahead.value_or(o_state.rowCount);
  o_state.ahead.reset();
}

// The rows in view that there are.
ui::RowRange inView(const RowListState& i_state) {
  ui::RowRange view = within(i_state.visible, i_state.rowCount);
  view.count = std::min(view.count, TALLEST_VIEW);
  return view;
}

// Whether there are rows on screen that must follow the end of the list.
bool isFollowing(const RowListState& i_state) {
  return i_state.scroll.following && inView(i_state).count > 0U;
}

// Asks for what is missing, if it has not been asked for already.
void want(RowListState& o_state, Outs& o_out) {
  const ui::RowRange view = inView(o_state);
  // While seeking, another fetch would take the place of the one waiting.
  if (std::holds_alternative<RowsSeeking>(o_state.phase) || view.count == 0U) {
    return;
  }
  if (!covers(heldRows(o_state), view)) {
    if (!isAsked(o_state, view)) {
      ask(view, o_state, o_out);
    }
    return;  // nothing more until the screen is filled
  }
  if (o_state.ahead) {
    // One at a time: a newer fetch would take the place of the one on its way,
    // and with rows coming fast none would ever be the newest.
    if (!o_state.pending) {
      const uint64_t count =
          std::min(*o_state.ahead, std::max(view.count * 2U, FEWEST_AT_END));
      ask({*o_state.ahead - count, count}, o_state, o_out);
    }
    return;
  }
  const ui::RowRange near = around(view, view.count / 2U, o_state.rowCount);
  if (!covers(heldRows(o_state), near) && !isAsked(o_state, near)) {
    ask(around(view, view.count, o_state.rowCount), o_state, o_out);
  }
}

// Asks for the screen from a line on, and one more below it, and waits.
void seek(const LineId i_line, const SeekPurpose i_purpose, const bool i_stale,
          const uint64_t i_rowCount, RowListState& o_state, Outs& o_out) {
  const uint64_t count = std::max<uint64_t>(inView(o_state).count, 1U) * 2U;
  const uint64_t ticket = ++o_state.lastTicket;
  o_state.pending.reset();
  o_state.jumpTo.reset();
  o_state.phase = RowsSeeking{i_line, i_purpose, ticket, i_rowCount, i_stale};
  o_out.emplace_back(RowsWanted{i_line, static_cast<uint32_t>(count), ticket});
}

// The user did something else while a line was sought: give it up.
void abandon(const RowsSeeking& i_seek, RowListState& o_state) {
  if (i_seek.stale) {
    forgetRows(o_state);
    o_state.rowCount = i_seek.rowCount;
  }
  o_state.phase = RowsShowing{};
}

// One function for each message. A message without one stops the build.

void on(const RowsReported& i_msg, RowListState& o_state, Outs& o_out) {
  o_state.jumpTo.reset();  // the table has had it
  if (const auto* const sought = std::get_if<RowsSeeking>(&o_state.phase)) {
    // Selecting in stale rows means nothing, so only scrolling counts there.
    const bool acted =
        moved(o_state.scroll, i_msg.scroll) ||
        (!sought->stale && !same(o_state.selection, i_msg.selection));
    if (!acted) {
      o_state.visible = i_msg.visible;
      return;
    }
    const bool stale = sought->stale;
    abandon(RowsSeeking{*sought}, o_state);
    o_state.scroll = i_msg.scroll;
    o_state.visible = i_msg.visible;
    o_state.selection = stale ? std::nullopt : i_msg.selection;
    want(o_state, o_out);
    return;
  }
  o_state.scroll = i_msg.scroll;
  o_state.visible = i_msg.visible;
  o_state.selection = i_msg.selection;
  if (!o_state.scroll.following) {
    catchUp(o_state);
  }
  want(o_state, o_out);
}

void on(const RowsCounted& i_msg, RowListState& o_state, Outs& o_out) {
  if (auto* const sought = std::get_if<RowsSeeking>(&o_state.phase)) {
    sought->rowCount = i_msg.rowCount;
    if (!sought->stale) {
      o_state.rowCount = i_msg.rowCount;
    }
    return;
  }
  if (isFollowing(o_state) && i_msg.rowCount > o_state.rowCount) {
    o_state.ahead = i_msg.rowCount;
  } else {
    o_state.rowCount = i_msg.rowCount;
    o_state.ahead.reset();
  }
  want(o_state, o_out);
}

// Puts the line just found where it was sought for: at the top, as it was, or
// brought into view and selected. With no line at or after it, the answer is
// the end of the rows, which is shown.
void land(const RowsArrived& i_msg, const RowsSeeking& i_seek,
          RowListState& o_state) {
  o_state.rowCount = std::max(i_seek.rowCount, i_msg.rowCount);
  o_state.firstHeld = i_msg.firstRow;
  o_state.held = i_msg.rows;
  o_state.marks = i_msg.marks;
  o_state.phase = RowsShowing{};
  const uint64_t shown = std::min(o_state.visible.count, o_state.rowCount);

  if (i_seek.purpose == SEEK_PURPOSE_REVEAL && i_msg.anchorRow) {
    const uint64_t row = *i_msg.anchorRow;
    if (i_seek.stale) {
      o_state.scroll.position = {};
    }
    o_state.scroll.following = false;
    o_state.selection = ui::TableSelection{row, row};
    o_state.jumpTo = row;
    // Where the table will put the view, so that its rows are asked for now.
    if (i_seek.stale || row < o_state.visible.first ||
        row >= o_state.visible.first + o_state.visible.count) {
      o_state.visible.first = row - std::min(row, shown / 2U);
    }
    return;
  }
  const uint64_t top = i_msg.anchorRow.value_or(o_state.rowCount - shown);
  const double offset = i_msg.anchorRow ? o_state.scroll.position.offset : 0.0;
  o_state.scroll = {{top, offset}, false};
  o_state.visible.first = top;
}

void on(const RowsArrived& i_msg, RowListState& o_state, Outs& o_out) {
  if (const auto* const sought = std::get_if<RowsSeeking>(&o_state.phase)) {
    if (i_msg.ticket == sought->ticket) {
      land(i_msg, RowsSeeking{*sought}, o_state);
      want(o_state, o_out);
    }
    return;
  }
  std::optional<PendingFetch> answered;
  if (o_state.pending && o_state.pending->ticket == i_msg.ticket) {
    answered = std::exchange(o_state.pending, std::nullopt);
  }
  // The answer can be ahead of the news of the count.
  const uint64_t newest =
      std::max(o_state.ahead.value_or(o_state.rowCount), i_msg.rowCount);
  const bool follows = isFollowing(o_state);
  if (!follows) {
    o_state.rowCount = newest;
    o_state.ahead.reset();
  }

  // An older answer must not take the place of rows that fill the screen.
  const ui::RowRange view = inView(o_state);
  const ui::RowRange arrived{i_msg.firstRow, i_msg.rows.size()};
  const uint64_t end = arrived.first + arrived.count;
  // Following, rows further on that fill the screen move the end to theirs.
  const bool onward =
      follows && end > o_state.rowCount && arrived.count >= view.count;
  if (view.count == 0U || !covers(heldRows(o_state), view) ||
      covers(arrived, view) || onward) {
    o_state.firstHeld = i_msg.firstRow;
    o_state.held = i_msg.rows;
    o_state.marks = i_msg.marks;
  }
  if (follows) {
    if (onward) {
      o_state.rowCount = end;
      // Where the table will put the view, so that no row left behind is asked
      // for.
      o_state.visible.first = end - std::min<uint64_t>(view.count, end);
    }
    o_state.ahead =
        newest > o_state.rowCount ? std::optional(newest) : std::nullopt;
  }

  // Fewer rows than asked for means they could not be read. Asking again at
  // once would go on for ever, so the next move or new count asks.
  if (answered && !covers(arrived, within(answered->rows, i_msg.rowCount))) {
    catchUp(o_state);  // the end is not held back for rows that will not come
    return;
  }
  want(o_state, o_out);
}

void on(const RowsReload&, RowListState& o_state, Outs& o_out) {
  std::optional<LineId> line;
  SeekPurpose purpose = SEEK_PURPOSE_KEEP_PLACE;
  if (const auto* const sought = std::get_if<RowsSeeking>(&o_state.phase)) {
    line = sought->line;  // still after the same one
    purpose = sought->purpose;
  } else if (!o_state.scroll.following && o_state.rowCount > 0U) {
    line = o_state.topLine;
  }
  o_state.pending.reset();
  o_state.selection.reset();
  o_state.jumpTo.reset();

  if (!line) {
    // Nowhere to return to, or following the newest row: start over.
    forgetRows(o_state);
    o_state.rowCount = 0U;
    o_state.visible = {};
    o_state.scroll.position = {};
    o_state.topLine.reset();
    o_state.phase = RowsShowing{};
    return;
  }
  // The rows held are of the old filters, so they are not drawn any more. The
  // count and the scroll stay until the line is found, or the table would
  // report a move, which gives the line up.
  o_state.held.clear();
  o_state.marks.clear();
  // None of the new rows have been heard of.
  seek(*line, purpose, true, 0U, o_state, o_out);
}

void on(const RowsReveal& i_msg, RowListState& o_state, Outs& o_out) {
  bool stale = false;
  uint64_t rowCount = o_state.rowCount;
  if (const auto* const sought = std::get_if<RowsSeeking>(&o_state.phase)) {
    stale = sought->stale;
    rowCount = sought->rowCount;
  }
  // Rows arriving must not move the view while the line is sought.
  o_state.scroll.following = false;
  if (!stale) {
    catchUp(o_state);
    rowCount = o_state.rowCount;
  }
  seek(i_msg.line, SEEK_PURPOSE_REVEAL, stale, rowCount, o_state, o_out);
}

void on(const RowsCopyPressed& i_msg, RowListState& o_state, Outs& o_out) {
  // While the rows are being read again, their numbers are not to be trusted.
  const auto* const sought = std::get_if<RowsSeeking>(&o_state.phase);
  if (sought == nullptr || !sought->stale) {
    o_out.emplace_back(SelectedLines::gather(o_state, i_msg.rows, i_msg.as));
  }
}

void on(const RowsClear&, RowListState& o_state, Outs&) {
  const uint64_t lastTicket = o_state.lastTicket;
  o_state = RowListState{};
  o_state.lastTicket = lastTicket;
}

void on(const RowsMarked& i_msg, RowListState& o_state, Outs&) {
  o_state.marks = i_msg.marks;
}

void on(const RowsFollow& i_msg, RowListState& o_state, Outs& o_out) {
  // Following gives up a line being sought. Pausing leaves it be.
  if (const auto* const sought = std::get_if<RowsSeeking>(&o_state.phase);
      sought != nullptr && i_msg.following) {
    abandon(RowsSeeking{*sought}, o_state);
  }
  o_state.scroll.following = i_msg.following;
  if (!i_msg.following) {
    catchUp(o_state);
  }
  want(o_state, o_out);
}

}  // namespace

mvu::Step<RowListState, RowListOut> RowListUpdate::apply(
    RowListState i_state, const RowListMsg& i_msg) {
  Outs out;
  std::visit([&i_state, &out](const auto& i_one) { on(i_one, i_state, out); },
             i_msg);
  SelectedLines::keep(i_state);
  // Kept up with, so that a reload knows where the user was.
  if (std::holds_alternative<RowsShowing>(i_state.phase)) {
    if (const Row* const top =
            RowList::at(i_state, i_state.scroll.position.row)) {
      i_state.topLine = top->id;
    }
  }
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::logcat
