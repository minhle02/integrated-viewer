#include "iv/logcat/app/stream/StreamUpdate.h"

#include <algorithm>
#include <format>
#include <optional>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace iv::logcat {
namespace {

using Outs = std::vector<StreamOut>;

bool isReady(const StreamState& i_state, const std::string& i_serial) {
  return std::ranges::any_of(
      i_state.devices, [&i_serial](const ports::Device& i_device) {
        return i_device.serial == i_serial &&
               i_device.status == ports::DEVICE_STATUS_READY;
      });
}

// Forgets the stream shown, but not the devices.
void forget(StreamState& o_state) {
  o_state.phase = StreamNone{};
  o_state.serial.clear();
  o_state.file = {};
  o_state.lineCount = 0U;
  o_state.joinState = JOIN_STATE_NONE;
  o_state.readError.reset();
}

// Starts the join that waits, if its device is ready now. If the devices are
// known and it is not among the ready ones, the join is dropped: the device
// the other window streamed from has gone.
void tryJoin(StreamState& o_state, Outs& o_out) {
  if (!o_state.join || StreamUpdate::isActive(o_state) || !o_state.chosen) {
    return;
  }
  if (StreamUpdate::canStart(o_state)) {
    o_out.emplace_back(StreamStartWanted{*o_state.chosen, o_state.join});
    return;
  }
  if (o_state.devicesError || !o_state.devices.empty()) {
    const base::Error why = o_state.devicesError.value_or(
        base::Error{base::ERROR_CODE_NOT_FOUND,
                    std::format("{} is not ready", *o_state.chosen)});
    o_out.emplace_back(StreamJoinDropped{*o_state.join, why});
    o_state.join.reset();
  }
}

// One function for each message. A message without one stops the build.

void on(const DeviceChosen& i_msg, StreamState& o_state, Outs&) {
  if (isReady(o_state, i_msg.serial)) {
    o_state.chosen = i_msg.serial;
  }
}

void on(const StreamStartPressed&, const StreamState& i_state, Outs& o_out) {
  if (!StreamUpdate::isActive(i_state) && StreamUpdate::canStart(i_state)) {
    o_out.emplace_back(
        StreamStartWanted{i_state.chosen.value_or(""), std::nullopt});
  }
}

// The device is taken as it is named, listed or not: the list may not have
// come yet.
void on(const StreamJoinWanted& i_msg, StreamState& o_state, Outs& o_out) {
  o_state.chosen = i_msg.serial;
  o_state.join = i_msg.file;
  tryJoin(o_state, o_out);
}

void on(const StreamStopPressed&, const StreamState& i_state, Outs& o_out) {
  if (StreamUpdate::isActive(i_state)) {
    o_out.emplace_back(StreamStopWanted{});
  }
}

void on(const DevicesRetryPressed&, StreamState&, Outs& o_out) {
  o_out.emplace_back(DevicesRetryWanted{});
}

void on(const StreamPausePressed&, const StreamState& i_state, Outs& o_out) {
  if (StreamUpdate::isShown(i_state)) {
    o_out.emplace_back(StreamFollowWanted{false});
  }
}

void on(const StreamResumePressed&, const StreamState& i_state, Outs& o_out) {
  if (StreamUpdate::isShown(i_state)) {
    o_out.emplace_back(StreamFollowWanted{true});
  }
}

void on(const StreamBegan&, StreamState& o_state, Outs&) {
  forget(o_state);
  o_state.phase = StreamStarting{};
  o_state.serial = o_state.chosen.value_or("");
  if (std::exchange(o_state.join, std::nullopt)) {
    o_state.joinState = JOIN_STATE_JOINING;
  }
  ++o_state.ticket;
}

void on(const StreamClosed&, StreamState& o_state, Outs& o_out) {
  if (StreamUpdate::isActive(o_state)) {
    o_out.emplace_back(StreamStopWanted{});
  }
  forget(o_state);
}

// The device to pick is the one picked before, while it is listed. Otherwise it
// is the only one that is ready, if there is just one.
void on(const DevicesListed& i_msg, StreamState& o_state, Outs& o_out) {
  o_state.devices = i_msg.list.devices;
  o_state.devicesError = i_msg.list.error;
  if (o_state.join) {
    tryJoin(o_state, o_out);
    return;
  }
  if (o_state.chosen && std::ranges::contains(o_state.devices, *o_state.chosen,
                                              &ports::Device::serial)) {
    return;
  }
  const auto ready = [](const ports::Device& i_device) {
    return i_device.status == ports::DEVICE_STATUS_READY;
  };
  if (std::ranges::count_if(o_state.devices, ready) == 1) {
    o_state.chosen = std::ranges::find_if(o_state.devices, ready)->serial;
  }
}

// News of another stream than the one shown is dropped. A stream starts once
// its file is made, and that is when the file is loaded.
void on(const StreamReported& i_msg, StreamState& o_state, Outs& o_out) {
  const StreamChanged& change = i_msg.change;
  if (!StreamUpdate::isShown(o_state) || change.ticket != o_state.ticket) {
    return;
  }
  if (!change.file.path.empty()) {
    o_state.file = change.file;
    if (change.status == STREAM_STATUS_STARTING) {
      o_out.emplace_back(StreamLoadWanted{change.file});
    }
  }
  o_state.joinState = change.join;
  if (change.status == STREAM_STATUS_RUNNING) {
    o_state.phase = StreamRunning{};
  } else if (change.status == STREAM_STATUS_STOPPED) {
    o_state.phase = StreamStopped{change.error};
  }
}

void on(const StreamCounted& i_msg, StreamState& o_state, Outs&) {
  if (StreamUpdate::isShown(o_state)) {
    o_state.lineCount = i_msg.lineCount;
  }
}

void on(const StreamReadFailed& i_msg, StreamState& o_state, Outs&) {
  if (StreamUpdate::isShown(o_state)) {
    o_state.readError = i_msg.error;
  }
}

}  // namespace

mvu::Step<StreamState, StreamOut> StreamUpdate::apply(StreamState i_state,
                                                      const StreamMsg& i_msg) {
  Outs out;
  std::visit([&i_state, &out](const auto& i_one) { on(i_one, i_state, out); },
             i_msg);
  return {std::move(i_state), std::move(out)};
}

bool StreamUpdate::isShown(const StreamState& i_state) {
  return !std::holds_alternative<StreamNone>(i_state.phase);
}

bool StreamUpdate::isActive(const StreamState& i_state) {
  return std::holds_alternative<StreamStarting>(i_state.phase) ||
         std::holds_alternative<StreamRunning>(i_state.phase);
}

bool StreamUpdate::canStart(const StreamState& i_state) {
  return i_state.chosen && isReady(i_state, *i_state.chosen);
}

}  // namespace iv::logcat
