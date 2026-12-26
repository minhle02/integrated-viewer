#include "iv/adbdevicejobs/AdbDeviceJobsUpdate.h"

#include <utility>
#include <variant>

#include "CommandSteps.h"
#include "CopySteps.h"
#include "JobBook.h"
#include "StreamSteps.h"
#include "iv/mvu/Overloaded.h"

namespace iv::adbdevicejobs {
namespace {

uint32_t channelOf(const ports::IoEvent& i_event) {
  return std::visit(
      [](const auto& i_one) -> uint32_t { return i_one.channel.local; },
      i_event);
}

void onChannel(AdbDeviceJobsState& o_state, ports::IoEvent&& i_event,
               JobOuts& o_out) {
  const uint32_t number = channelOf(i_event);
  const auto found = o_state.tags.find(number);
  if (found == o_state.tags.end()) {
    return;  // of work that has ended
  }
  const JobTag tag = found->second;
  switch (tag.part) {
    case JOB_PART_COMMAND:
      CommandSteps::onCommand(o_state, tag.client, std::move(i_event), o_out);
      return;
    case JOB_PART_COPY:
      CopySteps::onCopy(o_state, tag.client, std::move(i_event), o_out);
      return;
    case JOB_PART_STREAM:
      StreamSteps::onStream(o_state, tag.client, tag.item, std::move(i_event),
                            o_out);
      return;
    case JOB_PART_MAX:
      return;
  }
}

void onTimer(AdbDeviceJobsState& o_state, const io::TimerFired& i_fired,
             JobOuts& o_out) {
  const auto found = o_state.tags.find(i_fired.timer);
  if (found == o_state.tags.end()) {
    return;
  }
  const JobTag tag = found->second;
  switch (tag.part) {
    case JOB_PART_COMMAND:
      CommandSteps::commandTimedOut(o_state, tag.client, o_out);
      return;
    case JOB_PART_COPY:
      CopySteps::timedOut(o_state, tag.client, o_out);
      return;
    case JOB_PART_STREAM:
      StreamSteps::timedOut(o_state, tag.client, tag.item, o_out);
      return;
    case JOB_PART_MAX:
      return;
  }
}

void leave(AdbDeviceJobsState& o_state, const uint32_t i_client,
           JobOuts& o_out) {
  if (!o_state.clients.contains(i_client)) {
    return;
  }
  CommandSteps::drop(o_state, i_client, o_out);
  CopySteps::drop(o_state, i_client, o_out);
  StreamSteps::drop(o_state, i_client, o_out);
  o_state.clients.erase(i_client);
}

void endClient(AdbDeviceJobsState& o_state, const uint32_t i_client,
               JobOuts& o_out) {
  if (!o_state.clients.contains(i_client)) {
    return;
  }
  CopySteps::drop(o_state, i_client, o_out);
  StreamSteps::drop(o_state, i_client, o_out);
}

}  // namespace

AdbDeviceJobsState AdbDeviceJobsUpdate::initial(io::Reply<Msg> i_self,
                                                const JobTimes& i_times) {
  AdbDeviceJobsState state;
  state.self = std::move(i_self);
  state.times = i_times;
  return state;
}

mvu::Step<AdbDeviceJobsState, AdbDeviceJobsUpdate::Out>
AdbDeviceJobsUpdate::apply(State i_state, Msg&& i_msg) {
  JobOuts out;
  std::visit(mvu::Overloaded{
                 [&](ports::IoEvent& i_event) {
                   onChannel(i_state, std::move(i_event), out);
                 },
                 [&](const io::TimerFired& i_fired) {
                   onTimer(i_state, i_fired, out);
                 },
                 [&](const JobsJoin& i_join) {
                   i_state.clients.try_emplace(i_join.client);
                 },
                 [&](const JobsLeave& i_leave) {
                   leave(i_state, i_leave.client, out);
                 },
                 [&](JobsShell& i_shell) {
                   CommandSteps::shell(i_state, std::move(i_shell), out);
                 },
                 [&](JobsOpenStream& i_open) {
                   StreamSteps::open(i_state, std::move(i_open), out);
                 },
                 [&](JobsStreamWrite& i_write) {
                   StreamSteps::write(i_state, std::move(i_write), out);
                 },
                 [&](const JobsStreamFill& i_fill) {
                   StreamSteps::fill(i_state, i_fill, out);
                 },
                 [&](const JobsStreamClose& i_close) {
                   StreamSteps::close(i_state, i_close, out);
                 },
                 [&](JobsPush& i_push) {
                   CopySteps::push(i_state, std::move(i_push), out);
                 },
                 [&](const JobsEndClient& i_end) {
                   endClient(i_state, i_end.client, out);
                 },
                 [&](JobsPieceRead& i_piece) {
                   CopySteps::pieceRead(i_state, std::move(i_piece), out);
                 },
             },
             i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::adbdevicejobs
