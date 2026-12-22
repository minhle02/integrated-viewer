#include "iv/logcat/app/copy/CopyUpdate.h"

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/copy/CopyText.h"

namespace iv::logcat {
namespace {

using Outs = std::vector<CopyOut>;

// The text of the rows, on the clipboard. A filter of no value leaves the
// clipboard as it was.
void finish(const std::map<uint64_t, Row>& i_rows, const bool i_cut,
            const CopyAs i_as, const std::vector<std::string>& i_files,
            CopyState& o_state, Outs& o_out) {
  CopiedText copied = CopyText::of(i_rows, i_as, i_files);
  o_state.phase = CopyDone{i_rows.size(), i_cut, i_as, copied.valueCount};
  if (copied.valueCount != 0U || !i_as.filter) {
    o_out.emplace_back(CopyTextReady{std::move(copied.text)});
  }
}

// One function for each message. A message without one stops the build.

void on(const CopyStarted& i_msg, CopyState& o_state, Outs& o_out) {
  if (i_msg.missing.empty()) {
    if (!i_msg.rows.empty()) {
      finish(i_msg.rows, i_msg.cut, i_msg.as, i_msg.files, o_state, o_out);
    }
    return;
  }
  const uint64_t ticket = ++o_state.lastTicket;
  o_state.phase =
      CopyCollecting{i_msg.from, ticket,   i_msg.missing, i_msg.rows,
                     i_msg.cut,  i_msg.as, i_msg.files};
  o_out.emplace_back(
      CopyRowsWanted{FetchCopy{i_msg.from, i_msg.missing, ticket}});
}

void on(const CopyArrived& i_msg, CopyState& o_state, Outs& o_out) {
  auto* const collecting = std::get_if<CopyCollecting>(&o_state.phase);
  if (collecting == nullptr || collecting->ticket != i_msg.ticket) {
    return;
  }
  // The rows are those asked for, in the same order.
  std::map<uint64_t, Row> rows = std::move(collecting->rows);
  size_t next = 0U;
  for (const RowSpan& span : collecting->wanted) {
    for (uint64_t row = span.first; row < span.first + span.count; ++row) {
      if (next == i_msg.rows.size()) {
        o_state.phase = CopyIncomplete{};
        return;
      }
      rows.insert_or_assign(row, i_msg.rows[next]);
      ++next;
    }
  }
  // Taken out first: finish replaces the phase that holds them.
  const bool cut = collecting->cut;
  const CopyAs as = collecting->as;
  const std::vector<std::string> files = std::move(collecting->files);
  finish(rows, cut, as, files, o_state, o_out);
}

void on(const CopyDropped& i_msg, CopyState& o_state, Outs&) {
  const auto* const collecting = std::get_if<CopyCollecting>(&o_state.phase);
  if (collecting != nullptr && collecting->from == i_msg.from) {
    o_state.phase = CopyIdle{};
  }
}

}  // namespace

mvu::Step<CopyState, CopyOut> CopyUpdate::apply(CopyState i_state,
                                                const CopyMsg& i_msg) {
  Outs out;
  std::visit([&i_state, &out](const auto& i_one) { on(i_one, i_state, out); },
             i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::logcat
