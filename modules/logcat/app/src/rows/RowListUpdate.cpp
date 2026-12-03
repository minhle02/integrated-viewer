#include "iv/logcat/app/rows/RowListUpdate.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/rows/RowList.h"

namespace iv::logcat {
namespace {

using Outs = std::vector<RowListOut>;

// A screen and a screen on each side of it must fit in one fetch, of which the
// engine takes 10,000 rows at most. A view is taken to be no taller than this,
// or its rows would be asked for again and again.
constexpr uint64_t TALLEST_VIEW = 3000U;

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

// Drops the rows, which no longer are what their numbers say.
void forgetRows(RowListState& o_state) {
  o_state.held.clear();
  o_state.firstHeld = 0U;
  o_state.pending.reset();
  o_state.selection.reset();
}

// The rows in view that there are.
ui::RowRange inView(const RowListState& i_state) {
  ui::RowRange view = within(i_state.visible, i_state.rowCount);
  view.count = std::min(view.count, TALLEST_VIEW);
  return view;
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
  const ui::RowRange near = around(view, view.count / 2U, o_state.rowCount);
  if (!covers(heldRows(o_state), near) && !isAsked(o_state, near)) {
    ask(around(view, view.count, o_state.rowCount), o_state, o_out);
  }
}

// One function for each message. A message without one stops the build.

void on(const RowsReported& i_msg, RowListState& o_state, Outs& o_out) {
  if (const auto* const seek = std::get_if<RowsSeeking>(&o_state.phase)) {
    if (!moved(o_state.scroll, i_msg.scroll)) {
      // A selection would be of the old rows.
      o_state.visible = i_msg.visible;
      return;
    }
    // The user scrolls: give up the line, and show what there is now.
    o_state.rowCount = seek->rowCount;
    forgetRows(o_state);
    o_state.phase = RowsShowing{};
    o_state.scroll = i_msg.scroll;
    o_state.visible = i_msg.visible;
    want(o_state, o_out);
    return;
  }
  o_state.scroll = i_msg.scroll;
  o_state.visible = i_msg.visible;
  o_state.selection = i_msg.selection;
  want(o_state, o_out);
}

void on(const RowsCounted& i_msg, RowListState& o_state, Outs& o_out) {
  if (auto* const seek = std::get_if<RowsSeeking>(&o_state.phase)) {
    seek->rowCount = i_msg.rowCount;
    return;
  }
  o_state.rowCount = i_msg.rowCount;
  want(o_state, o_out);
}

// The line sought is here, or the next one there is: it goes where the line
// was, at the top. With none at or after it, the answer is the end of the rows.
void land(const RowsArrived& i_msg, const uint64_t i_rowCount,
          RowListState& o_state) {
  o_state.rowCount = std::max(i_rowCount, i_msg.rowCount);
  o_state.firstHeld = i_msg.firstRow;
  o_state.held = i_msg.rows;
  const uint64_t shown = std::min(o_state.visible.count, o_state.rowCount);
  const uint64_t top = i_msg.anchorRow.value_or(o_state.rowCount - shown);
  const double offset = i_msg.anchorRow ? o_state.scroll.position.offset : 0.0;
  o_state.scroll = {{top, offset}, false};
  o_state.visible.first = top;
  o_state.phase = RowsShowing{};
}

void on(const RowsArrived& i_msg, RowListState& o_state, Outs& o_out) {
  if (const auto* const seek = std::get_if<RowsSeeking>(&o_state.phase)) {
    if (i_msg.ticket == seek->ticket) {
      land(i_msg, seek->rowCount, o_state);
      want(o_state, o_out);
    }
    return;
  }
  std::optional<PendingFetch> answered;
  if (o_state.pending && o_state.pending->ticket == i_msg.ticket) {
    answered = std::exchange(o_state.pending, std::nullopt);
  }
  // The answer can be ahead of the news of the count.
  o_state.rowCount = std::max(o_state.rowCount, i_msg.rowCount);

  // An older answer must not take the place of rows that fill the screen.
  const ui::RowRange view = inView(o_state);
  const ui::RowRange arrived{i_msg.firstRow, i_msg.rows.size()};
  if (view.count == 0U || !covers(heldRows(o_state), view) ||
      covers(arrived, view)) {
    o_state.firstHeld = i_msg.firstRow;
    o_state.held = i_msg.rows;
  }

  // Fewer rows than asked for means they could not be read. Asking again at
  // once would go on for ever, so the next move or new count asks.
  if (answered && !covers(arrived, within(answered->rows, i_msg.rowCount))) {
    return;
  }
  want(o_state, o_out);
}

void on(const RowsReload&, RowListState& o_state, Outs& o_out) {
  std::optional<LineId> line;
  if (const auto* const seek = std::get_if<RowsSeeking>(&o_state.phase)) {
    line = seek->line;  // still after the same one
  } else if (!o_state.scroll.following && o_state.rowCount > 0U) {
    line = o_state.topLine;
  }
  o_state.pending.reset();
  o_state.selection.reset();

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
  // The screen from the line on, and one more below it.
  const uint64_t count = std::max<uint64_t>(inView(o_state).count, 1U) * 2U;
  const uint64_t ticket = ++o_state.lastTicket;
  o_state.phase = RowsSeeking{*line, ticket, 0U};
  o_out.emplace_back(RowsWanted{*line, static_cast<uint32_t>(count), ticket});
}

void on(const RowsClear&, RowListState& o_state, Outs&) {
  const uint64_t lastTicket = o_state.lastTicket;
  o_state = RowListState{};
  o_state.lastTicket = lastTicket;
}

}  // namespace

mvu::Step<RowListState, RowListOut> RowListUpdate::apply(
    RowListState i_state, const RowListMsg& i_msg) {
  Outs out;
  std::visit([&i_state, &out](const auto& i_one) { on(i_one, i_state, out); },
             i_msg);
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
