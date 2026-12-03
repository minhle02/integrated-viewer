#include "iv/logcat/app/rows/RowListUpdate.h"

#include <algorithm>
#include <cstdint>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

namespace iv::logcat {
namespace {

using Outs = std::vector<RowListOut>;

// A screen and a screen on each side of it must fit in one fetch, of which the
// engine takes 10,000 rows at most. A view is taken to be no taller than this,
// or its rows would be asked for again and again.
constexpr uint64_t TALLEST_VIEW = 3000U;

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

// The rows in view that there are.
ui::RowRange inView(const RowListState& i_state) {
  ui::RowRange view = within(i_state.visible, i_state.rowCount);
  view.count = std::min(view.count, TALLEST_VIEW);
  return view;
}

// Asks for what is missing, if it has not been asked for already.
void want(RowListState& o_state, Outs& o_out) {
  const ui::RowRange view = inView(o_state);
  if (view.count == 0U) {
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
  o_state.scroll = i_msg.scroll;
  o_state.visible = i_msg.visible;
  o_state.selection = i_msg.selection;
  want(o_state, o_out);
}

void on(const RowsCounted& i_msg, RowListState& o_state, Outs& o_out) {
  o_state.rowCount = i_msg.rowCount;
  want(o_state, o_out);
}

void on(const RowsArrived& i_msg, RowListState& o_state, Outs& o_out) {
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
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::logcat
