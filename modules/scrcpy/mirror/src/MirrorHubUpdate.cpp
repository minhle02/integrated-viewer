#include "iv/scrcpy/mirror/MirrorHubUpdate.h"

#include <memory>
#include <utility>
#include <variant>

#include "HubBook.h"
#include "HubListingSteps.h"
#include "HubRunSteps.h"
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
      HubListingSteps::onListing(o_state, tag.mirror, std::move(i_event),
                                 o_out);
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
      HubListingSteps::timedOut(o_state, tag.mirror, o_out);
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
  HubListingSteps::drop(o_state, i_mirror, o_out);
  // A decoder on lease comes back to no mirror, and is not used again.
  o_state.mirrors.erase(i_mirror);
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
            i_state.mirrors[i_join.mirror].video = DecodeQueue(i_join.decoder);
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
            HubListingSteps::list(i_state, std::move(i_list), out);
          },
          [&](HubDecoded& i_decoded) {
            HubRunSteps::decoded(i_state, std::move(i_decoded), out);
          },
      },
      i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::scrcpy
