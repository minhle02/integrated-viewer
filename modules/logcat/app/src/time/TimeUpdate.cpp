#include "iv/logcat/app/time/TimeUpdate.h"

#include <utility>
#include <variant>
#include <vector>

#include "iv/logcat/app/time/TimeText.h"

namespace iv::logcat {
namespace {

using Outs = std::vector<TimeOut>;

TimeEntry& sideOf(TimeEntries& o_entries, const TimeSide i_side) {
  return i_side == TIME_SIDE_FROM ? o_entries.from : o_entries.to;
}

void ask(TimeState& o_state, Outs& o_out) {
  if (o_state.isTooOld) {
    return;
  }
  o_state.isAsking = true;
  o_out.emplace_back(TimeDaysWanted{++o_state.ticket});
}

// Applies the entries once the days are known.
void applyLater(TimeEntries i_entries, TimeState& o_state, Outs& o_out) {
  if (o_state.isTooOld) {
    return;
  }
  o_state.problem.reset();
  o_state.pending = std::move(i_entries);
  ask(o_state, o_out);
}

// Reads what waits, with the days there are, and gives it to the engine.
void applyPending(TimeState& o_state, Outs& o_out) {
  // One at a time: the answer to the one sent goes on with this one.
  if (!o_state.pending || o_state.sent) {
    return;
  }
  const TimeEntries entries = std::move(*o_state.pending);
  o_state.pending.reset();
  auto choice = TimeText::read(entries, o_state.days);
  if (!choice) {
    o_state.problem = std::move(choice.error());
    return;
  }
  // What was typed since stays as it is.
  if (o_state.entered == entries) {
    o_state.entered = choice->entries;
  }
  if (choice->limits == o_state.applied.limits) {
    o_state.applied = std::move(*choice);
    return;
  }
  o_out.emplace_back(TimeSubmitted{choice->limits});
  o_state.sent = std::move(*choice);
}

// One function for each message. A message without one stops the build.

void on(const TimePanelOpened&, TimeState& o_state, Outs& o_out) {
  ask(o_state, o_out);
}

void on(const TimeDaysAsked&, TimeState& o_state, Outs& o_out) {
  ask(o_state, o_out);
}

void on(const TimeDayPicked& i_msg, TimeState& o_state, Outs& o_out) {
  TimeEntry& entry = sideOf(o_state.entered, i_msg.side);
  entry.day = i_msg.day;
  if (i_msg.day.empty()) {
    entry.clock.clear();
  }
  applyLater(o_state.entered, o_state, o_out);
}

void on(const TimeClockEdited& i_msg, TimeState& o_state, Outs&) {
  sideOf(o_state.entered, i_msg.side).clock = i_msg.clock;
  o_state.problem.reset();
}

void on(const TimeStampPasted& i_msg, TimeState& o_state, Outs&) {
  sideOf(o_state.entered, i_msg.side) = i_msg.entry;
  o_state.problem.reset();
}

void on(const TimeApplyPressed&, TimeState& o_state, Outs& o_out) {
  applyLater(o_state.entered, o_state, o_out);
}

// The other limit stays as it is applied. If something else is entered for it,
// that goes on waiting.
void on(const TimeLinePicked& i_msg, TimeState& o_state, Outs& o_out) {
  TimeEntries entries = o_state.applied.entries;
  sideOf(entries, i_msg.side) = {i_msg.day, i_msg.clock};
  sideOf(o_state.entered, i_msg.side) = {i_msg.day, i_msg.clock};
  applyLater(std::move(entries), o_state, o_out);
}

void on(const TimeRangePicked& i_msg, TimeState& o_state, Outs& o_out) {
  o_state.entered = {i_msg.from, i_msg.to};
  applyLater(o_state.entered, o_state, o_out);
}

void on(const TimeClearPressed&, TimeState& o_state, Outs& o_out) {
  o_state.entered = {};
  o_state.problem.reset();
  o_state.pending = TimeEntries{};
  applyPending(o_state, o_out);
}

void on(const TimeRevertPressed&, TimeState& o_state, Outs&) {
  o_state.entered = o_state.applied.entries;
  o_state.problem.reset();
}

void on(const TimeCarried& i_msg, TimeState& o_state, Outs&) {
  o_state.carried = i_msg.carried;
}

// Only the newest question counts: an older answer may lack a day.
void on(const TimeDaysListed& i_msg, TimeState& o_state, Outs& o_out) {
  if (!o_state.isAsking || i_msg.ticket != o_state.ticket) {
    return;
  }
  o_state.isAsking = false;
  o_state.days = i_msg.days;
  applyPending(o_state, o_out);
}

void on(const TimeDaysRefused&, TimeState& o_state, Outs&) {
  const uint64_t ticket = o_state.ticket;
  o_state = {};
  o_state.ticket = ticket;
  o_state.isTooOld = true;
}

// Limits that are refused leave those before as they were.
void on(const TimeReplied& i_msg, TimeState& o_state, Outs& o_out) {
  if (!o_state.sent) {
    return;
  }
  if (i_msg.error) {
    o_state.problem = TimeProblem{std::nullopt, i_msg.error->error.message};
  } else {
    o_state.applied = std::move(*o_state.sent);
  }
  o_state.sent.reset();
  // What came while this one waited. Its days are known, or are being asked.
  if (!o_state.isAsking) {
    applyPending(o_state, o_out);
  }
}

void on(const TimeReset&, TimeState& o_state, Outs&) {
  TimeState fresh;
  fresh.ticket = o_state.ticket;
  fresh.carried = std::move(o_state.carried);
  fresh.isTooOld = o_state.isTooOld;
  o_state = std::move(fresh);
}

void on(const TimeCarriedLoaded&, TimeState& o_state, Outs& o_out) {
  if (!o_state.carried) {
    return;
  }
  o_state.entered = TimeText::entries(o_state.carried->limits);
  o_state.carried.reset();
  applyLater(o_state.entered, o_state, o_out);
}

void on(const TimeCarriedDropped&, TimeState& o_state, Outs&) {
  o_state.carried.reset();
}

}  // namespace

mvu::Step<TimeState, TimeOut> TimeUpdate::apply(TimeState i_state,
                                                const TimeMsg& i_msg) {
  Outs out;
  std::visit([&i_state, &out](const auto& i_one) { on(i_one, i_state, out); },
             i_msg);
  return {std::move(i_state), std::move(out)};
}

bool TimeUpdate::isOn(const TimeState& i_state) {
  return i_state.applied.limits.from || i_state.applied.limits.to;
}

bool TimeUpdate::isStaged(const TimeState& i_state) {
  const TimeEntries& entered = i_state.entered;
  return entered != i_state.applied.entries && i_state.pending != entered &&
         !(i_state.sent && i_state.sent->entries == entered);
}

}  // namespace iv::logcat
