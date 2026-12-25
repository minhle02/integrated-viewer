#include "iv/scrcpy/mirror/MirrorHubUpdate.h"

#include <memory>
#include <utility>
#include <variant>

#include "HubBook.h"
#include "HubCopySteps.h"
#include "HubRunSteps.h"
#include "HubShellSteps.h"
#include "HubStreamSteps.h"
#include "iv/mvu/Overloaded.h"

namespace iv::scrcpy {
namespace {

uint32_t channelOf(const ports::IoEvent& i_event) {
  return std::visit(
      [](const auto& i_one) -> uint32_t { return i_one.channel.local; },
      i_event);
}

void onChannel(MirrorHubState& o_state, ports::IoEvent&& i_event,
               HubOuts& o_out) {
  const uint32_t number = channelOf(i_event);
  const auto found = o_state.tags.find(number);
  if (found == o_state.tags.end()) {
    return;  // of work that has ended
  }
  const HubTag tag = found->second;
  switch (tag.part) {
    case HUB_PART_RUN:
      HubRunSteps::onChannel(o_state, tag, number, std::move(i_event), o_out);
      return;
    case HUB_PART_LISTING:
      HubShellSteps::onListing(o_state, tag.mirror, std::move(i_event), o_out);
      return;
    case HUB_PART_COMMAND:
      HubShellSteps::onCommand(o_state, tag.mirror, std::move(i_event), o_out);
      return;
    case HUB_PART_COPY:
      HubCopySteps::onCopy(o_state, tag.mirror, std::move(i_event), o_out);
      return;
    case HUB_PART_STREAM:
      HubStreamSteps::onStream(o_state, tag.mirror, tag.item,
                               std::move(i_event), o_out);
      return;
    default:
      return;
  }
}

void onTimer(MirrorHubState& o_state, const io::TimerFired& i_fired,
             HubOuts& o_out) {
  const auto found = o_state.tags.find(i_fired.timer);
  if (found == o_state.tags.end()) {
    return;
  }
  const HubTag tag = found->second;
  switch (tag.part) {
    case HUB_PART_RUN:
      HubRunSteps::onTimer(o_state, tag, i_fired.timer, o_out);
      return;
    case HUB_PART_LISTING:
      HubShellSteps::listingTimedOut(o_state, tag.mirror, o_out);
      return;
    case HUB_PART_COMMAND:
      HubShellSteps::commandTimedOut(o_state, tag.mirror, o_out);
      return;
    case HUB_PART_COPY:
      HubCopySteps::timedOut(o_state, tag.mirror, o_out);
      return;
    case HUB_PART_STREAM:
      HubStreamSteps::timedOut(o_state, tag.mirror, tag.item, o_out);
      return;
    default:
      return;
  }
}

void leave(MirrorHubState& o_state, const uint32_t i_mirror, HubOuts& o_out) {
  if (!o_state.mirrors.contains(i_mirror)) {
    return;
  }
  HubRunSteps::drop(o_state, i_mirror, o_out);
  HubShellSteps::drop(o_state, i_mirror, o_out);
  HubCopySteps::drop(o_state, i_mirror, o_out);
  HubStreamSteps::drop(o_state, i_mirror, o_out);
  // A decoder on lease comes back to no mirror, and is not used again.
  o_state.mirrors.erase(i_mirror);
}

void endDeviceWork(MirrorHubState& o_state, const uint32_t i_mirror,
                   HubOuts& o_out) {
  if (!o_state.mirrors.contains(i_mirror)) {
    return;
  }
  HubCopySteps::drop(o_state, i_mirror, o_out);
  HubStreamSteps::drop(o_state, i_mirror, o_out);
}

}  // namespace

MirrorHubState MirrorHubUpdate::initial(io::Reply<Msg> i_self,
                                        std::vector<std::byte> i_server,
                                        const MirrorTimes& i_times) {
  MirrorHubState state;
  state.self = std::move(i_self);
  state.times = i_times;
  state.server =
      std::make_shared<const std::vector<std::byte>>(std::move(i_server));
  return state;
}

mvu::Step<MirrorHubState, MirrorHubUpdate::Out> MirrorHubUpdate::apply(
    State i_state, Msg&& i_msg) {
  HubOuts out;
  std::visit(
      mvu::Overloaded{
          [&](ports::IoEvent& i_event) {
            onChannel(i_state, std::move(i_event), out);
          },
          [&](const io::TimerFired& i_fired) {
            onTimer(i_state, i_fired, out);
          },
          [&](const HubJoin& i_join) {
            i_state.mirrors[i_join.mirror].decoder = i_join.decoder;
          },
          [&](const HubLeave& i_leave) { leave(i_state, i_leave.mirror, out); },
          [&](HubStart& i_start) {
            HubRunSteps::start(i_state, std::move(i_start), out);
          },
          [&](const HubStop& i_stop) {
            HubRunSteps::stop(i_state, i_stop.mirror, out);
          },
          [&](const HubControl& i_control) {
            HubRunSteps::control(i_state, i_control, out);
          },
          [&](HubListDisplays& i_list) {
            HubShellSteps::list(i_state, std::move(i_list), out);
          },
          [&](HubShell& i_shell) {
            HubShellSteps::shell(i_state, std::move(i_shell), out);
          },
          [&](HubOpenStream& i_open) {
            HubStreamSteps::open(i_state, std::move(i_open), out);
          },
          [&](HubStreamWrite& i_write) {
            HubStreamSteps::write(i_state, std::move(i_write), out);
          },
          [&](const HubStreamFill& i_fill) {
            HubStreamSteps::fill(i_state, i_fill, out);
          },
          [&](const HubStreamClose& i_close) {
            HubStreamSteps::close(i_state, i_close, out);
          },
          [&](HubPush& i_push) {
            HubCopySteps::push(i_state, std::move(i_push), out);
          },
          [&](const HubEndDeviceWork& i_end) {
            endDeviceWork(i_state, i_end.mirror, out);
          },
          [&](HubDecoded& i_decoded) {
            HubRunSteps::decoded(i_state, std::move(i_decoded), out);
          },
          [&](HubPieceRead& i_piece) {
            HubCopySteps::pieceRead(i_state, std::move(i_piece), out);
          },
      },
      i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::scrcpy
