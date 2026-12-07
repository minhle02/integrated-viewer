#include "iv/logcat/app/copy/CopyUpdate.h"

#include <cstdint>
#include <map>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/copy/CopyLine.h"

namespace iv::logcat {
namespace {

using Outs = std::vector<CopyOut>;

// The lines in row order, one under another, with none after the last.
void finish(const std::map<uint64_t, std::string>& i_lines, const bool i_cut,
            CopyState& o_state, Outs& o_out) {
  std::string text;
  for (const auto& [row, line] : i_lines) {
    if (!text.empty()) {
      text += '\n';
    }
    text += line;
  }
  o_state.phase = CopyDone{i_lines.size(), i_cut};
  o_out.emplace_back(CopyTextReady{std::move(text)});
}

// One function for each message. A message without one stops the build.

void on(const CopyStarted& i_msg, CopyState& o_state, Outs& o_out) {
  if (i_msg.missing.empty()) {
    if (!i_msg.lines.empty()) {
      finish(i_msg.lines, i_msg.cut, o_state, o_out);
    }
    return;
  }
  const uint64_t ticket = ++o_state.lastTicket;
  o_state.phase =
      CopyCollecting{i_msg.from, ticket, i_msg.missing, i_msg.lines, i_msg.cut};
  o_out.emplace_back(
      CopyRowsWanted{FetchCopy{i_msg.from, i_msg.missing, ticket}});
}

void on(const CopyArrived& i_msg, CopyState& o_state, Outs& o_out) {
  auto* const collecting = std::get_if<CopyCollecting>(&o_state.phase);
  if (collecting == nullptr || collecting->ticket != i_msg.ticket) {
    return;
  }
  // The rows are those asked for, in the same order.
  std::map<uint64_t, std::string> lines = std::move(collecting->lines);
  size_t next = 0U;
  for (const RowSpan& span : collecting->wanted) {
    for (uint64_t row = span.first; row < span.first + span.count; ++row) {
      if (next == i_msg.rows.size()) {
        o_state.phase = CopyIncomplete{};
        return;
      }
      lines.insert_or_assign(row, CopyLine::of(i_msg.rows[next]));
      ++next;
    }
  }
  const bool cut = collecting->cut;
  finish(lines, cut, o_state, o_out);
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
