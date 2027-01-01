#include <catch2/catch_test_macros.hpp>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/logcat/app/time/TimeText.h"
#include "iv/logcat/app/time/TimeUpdate.h"
#include "iv/mvu/Compose.h"

namespace iv::logcat {
namespace {

using Outs = std::vector<TimeOut>;

Outs apply(TimeState& o_state, const TimeMsg& i_msg) {
  return mvu::Compose::child<TimeUpdate>(o_state, i_msg);
}

// The engine tells the days that were asked for last.
Outs tell(TimeState& o_state) {
  return apply(o_state, TimeDaysListed{o_state.ticket, {"11-20", "11-21"}});
}

// The limits given to the engine, in full, or "-" if none are.
std::string given(const Outs& i_out) {
  if (i_out.size() != 1U) {
    return "-";
  }
  const auto* const submitted = std::get_if<TimeSubmitted>(&i_out.front());
  return submitted == nullptr ? "-" : TimeText::full(submitted->limits);
}

bool asks(const Outs& i_out) {
  return i_out.size() == 1U &&
         std::holds_alternative<TimeDaysWanted>(i_out.front());
}

// 14:05 on 11-20 as From, taken by the engine.
TimeState filtered() {
  TimeState state;
  apply(state, TimeClockEdited{TIME_SIDE_FROM, "14:05"});
  apply(state, TimeApplyPressed{});
  tell(state);
  apply(state, TimeReplied{});
  return state;
}

TEST_CASE("Typing applies nothing until Enter, and a picked day applies") {
  TimeState state;
  CHECK(asks(apply(state, TimePanelOpened{})));
  CHECK(tell(state).empty());
  CHECK(apply(state, TimeClockEdited{TIME_SIDE_FROM, "14:05"}).empty());
  CHECK(asks(apply(state, TimeApplyPressed{})));
  CHECK(given(tell(state)) == "From 11-20 14:05:00.000");
  CHECK_FALSE(TimeUpdate::isOn(state));
  apply(state, TimeReplied{});
  CHECK(TimeUpdate::isOn(state));
  // The day that was left out shows.
  CHECK(state.entered.from == TimeEntry{"11-20", "14:05"});

  CHECK(asks(apply(state, TimeDayPicked{TIME_SIDE_TO, "11-21"})));
  CHECK(given(tell(state)) == "From 11-20 14:05:00.000 to 11-21 23:59:59.999");
  apply(state, TimeReplied{});

  // No day: the limit is gone, with its time.
  apply(state, TimeDayPicked{TIME_SIDE_FROM, ""});
  CHECK(given(tell(state)) == "Up to 11-21 23:59:59.999");
}

TEST_CASE("Entries that are wrong are not applied, and the panel says why") {
  TimeState state = filtered();
  apply(state, TimeClockEdited{TIME_SIDE_FROM, "25"});
  apply(state, TimeApplyPressed{});
  CHECK(tell(state).empty());
  CHECK(state.problem.has_value());
  CHECK(TimeText::label(state.applied.limits) == "from 14:05");
  // It stays when the panel opens again. Typing takes the words away.
  apply(state, TimePanelOpened{});
  CHECK(state.problem.has_value());
  apply(state, TimeClockEdited{TIME_SIDE_FROM, "2"});
  CHECK_FALSE(state.problem.has_value());
}

TEST_CASE("What is entered waits for Apply, and Reset takes it back") {
  TimeState state = filtered();
  CHECK_FALSE(TimeUpdate::isStaged(state));
  apply(state, TimeStampPasted{TIME_SIDE_FROM, {"11-20", "15:00:00.000"}});
  CHECK(TimeUpdate::isStaged(state));
  // The panel closes, and opens again for the second time.
  apply(state, TimePanelOpened{});
  tell(state);
  CHECK(state.entered.from.clock == "15:00:00.000");
  apply(state, TimeStampPasted{TIME_SIDE_TO, {"11-20", "16:00:00.000"}});

  TimeState reverted = state;
  CHECK(apply(reverted, TimeRevertPressed{}).empty());
  CHECK(reverted.entered == reverted.applied.entries);
  CHECK(reverted.entered.from == TimeEntry{"11-20", "14:05"});
  CHECK_FALSE(TimeUpdate::isStaged(reverted));

  // On its way to the engine, it does not wait for the user any more.
  apply(state, TimeApplyPressed{});
  CHECK_FALSE(TimeUpdate::isStaged(state));
  CHECK(given(tell(state)) == "From 11-20 15:00:00.000 to 11-20 16:00:00.000");
  CHECK_FALSE(TimeUpdate::isStaged(state));
  apply(state, TimeReplied{});
  CHECK_FALSE(TimeUpdate::isStaged(state));
}

TEST_CASE("The same limits again are not sent") {
  TimeState state = filtered();
  apply(state, TimeClockEdited{TIME_SIDE_FROM, "14:05:00"});
  apply(state, TimeApplyPressed{});
  CHECK(tell(state).empty());
  CHECK_FALSE(state.sent.has_value());
}

TEST_CASE("The time of a line changes one limit, and not what is typed") {
  TimeState state = filtered();
  apply(state, TimeClockEdited{TIME_SIDE_FROM, "9"});
  apply(state, TimeLinePicked{TIME_SIDE_TO, "11-21", "00:10:07.123"});
  CHECK(given(tell(state)) == "From 11-20 14:05:00.000 to 11-21 00:10:07.123");
  apply(state, TimeReplied{});
  // What was typed for the other limit goes on waiting.
  CHECK(state.entered.from.clock == "9");
  CHECK(TimeUpdate::isStaged(state));

  // A From after To.
  apply(state, TimeLinePicked{TIME_SIDE_FROM, "11-21", "00:11:00.000"});
  CHECK(tell(state).empty());
  CHECK(state.problem.value_or(TimeProblem{}).text == "From is later than To");
}

TEST_CASE("The times of two lines change both limits, and what is typed") {
  TimeState state = filtered();
  apply(state, TimeClockEdited{TIME_SIDE_FROM, "9"});
  apply(state,
        TimeRangePicked{{"11-20", "15:00:01.500"}, {"11-21", "00:10:07.123"}});
  CHECK(given(tell(state)) == "From 11-20 15:00:01.500 to 11-21 00:10:07.123");
  apply(state, TimeReplied{});
  CHECK(state.entered.from.clock == "15:00:01.500");
  CHECK_FALSE(TimeUpdate::isStaged(state));
}

TEST_CASE("Clear needs no days, and only an older answer is dropped") {
  TimeState state = filtered();
  const Outs cleared = apply(state, TimeClearPressed{});
  CHECK(given(cleared).empty());
  apply(state, TimeReplied{});
  CHECK_FALSE(TimeUpdate::isOn(state));
  CHECK(state.entered == TimeEntries{});
  CHECK(apply(state, TimeClearPressed{}).empty());

  apply(state, TimePanelOpened{});
  const uint64_t old = state.ticket;
  apply(state, TimeDaysAsked{});
  apply(state, TimeDaysListed{old, {"01-01"}});
  CHECK(state.days != std::vector<std::string>{"01-01"});
}

TEST_CASE("Entries wait while others are on their way to the engine") {
  TimeState state;
  apply(state, TimeLinePicked{TIME_SIDE_FROM, "11-20", "14:05:00.000"});
  CHECK(given(tell(state)) == "From 11-20 14:05:00.000");
  apply(state, TimeLinePicked{TIME_SIDE_FROM, "11-20", "15:05:00.000"});
  CHECK(tell(state).empty());
  CHECK(given(apply(state, TimeReplied{})) == "From 11-20 15:05:00.000");
  apply(state, TimeReplied{});
  CHECK(TimeText::label(state.applied.limits) == "from 15:05");
}

TEST_CASE("Limits that the engine refuses leave those before") {
  TimeState state = filtered();
  apply(state, TimeLinePicked{TIME_SIDE_FROM, "11-20", "15:05:00.000"});
  tell(state);
  apply(state, TimeReplied{RequestError{
                   std::nullopt, {base::ERROR_CODE_IO, "it is closed"}}});
  CHECK(TimeText::label(state.applied.limits) == "from 14:05");
  CHECK(state.problem.value_or(TimeProblem{}).text == "it is closed");
}

TEST_CASE("A new load drops the limits, and what is on its way") {
  TimeState state = filtered();
  apply(state, TimeDaysAsked{});
  const uint64_t ticket = state.ticket;
  apply(state, TimeReset{});
  CHECK_FALSE(TimeUpdate::isOn(state));
  CHECK(state.entered == TimeEntries{});
  apply(state, TimeDaysListed{ticket, {"01-01"}});
  CHECK(state.days.empty());
  // A question of the new load has another ticket.
  apply(state, TimeDaysAsked{});
  CHECK(state.ticket > ticket);
}

TEST_CASE("An engine that is too old is not asked again") {
  TimeState state;
  apply(state, TimePanelOpened{});
  apply(state, TimeDaysRefused{});
  apply(state, TimeReset{});
  CHECK(state.isTooOld);
  CHECK(apply(state, TimePanelOpened{}).empty());
  CHECK(apply(state, TimeDayPicked{TIME_SIDE_FROM, "11-20"}).empty());
  CHECK_FALSE(state.pending.has_value());
}

}  // namespace
}  // namespace iv::logcat
