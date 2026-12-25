#include "iv/device/DeviceWatchUpdate.h"

#include <algorithm>
#include <format>
#include <string>
#include <utility>

#include "iv/adb/ServiceName.h"
#include "iv/base/Log.h"
#include "iv/mvu/Overloaded.h"

namespace iv::device {
namespace {

using Out = DeviceWatchUpdate::Out;
using Outs = std::vector<Out>;

ports::DeviceStatus statusOf(const std::string& i_state) {
  if (i_state == "device") {
    return ports::DEVICE_STATUS_READY;
  }
  if (i_state == "offline") {
    return ports::DEVICE_STATUS_OFFLINE;
  }
  if (i_state == "unauthorized") {
    return ports::DEVICE_STATUS_UNAUTHORIZED;
  }
  return ports::DEVICE_STATUS_OTHER;
}

ports::DeviceSnapshot snapshotOf(
    const std::vector<adb::DeviceEntry>& i_entries) {
  ports::DeviceSnapshot snapshot;
  snapshot.devices.reserve(i_entries.size());
  for (const adb::DeviceEntry& entry : i_entries) {
    snapshot.devices.push_back(
        ports::Device{entry.serial, statusOf(entry.state)});
  }
  return snapshot;
}

void effect(Outs& o_out, io::Effect i_effect) {
  o_out.emplace_back(std::move(i_effect));
}

// Opens a new connection to the server and asks for the lists.
void connect(DeviceWatchState& o_state, Outs& o_out) {
  o_state.phase = DEVICE_WATCH_PHASE_CONNECTING;
  o_state.stream = adb::StreamUpdate::start({adb::ServiceName::trackDevices()});
  o_state.decoder = adb::DeviceListDecoder{};
  o_state.listed = false;
  effect(o_out, io::Open{DeviceWatchUpdate::CHANNEL, ports::AdbServer{}});
  effect(o_out,
         io::StartTimer{DeviceWatchUpdate::REPLY_TIMER, o_state.times.reply});
}

// The next try. It may start the server only if the user asked again; and
// each try that the user did not ask for waits twice as long after it fails.
void tryAgain(DeviceWatchState& o_state, Outs& o_out) {
  o_state.mayStart = std::exchange(o_state.retryAsked, false);
  o_state.pause = o_state.mayStart
                      ? o_state.times.firstPause
                      : std::min(o_state.pause * 2, o_state.times.longestPause);
  connect(o_state, o_out);
}

// Tells why there are no devices, and waits before the next try.
void report(DeviceWatchState& o_state, base::Error i_error, Outs& o_out) {
  if (!i_error.message.empty()) {
    IV_LOG_WARNING("device watch lost: {}", i_error.message);
  }
  o_out.emplace_back(ports::DeviceSnapshot{{}, std::move(i_error)});
  if (o_state.listed) {
    o_state.pause = o_state.times.firstPause;
  }
  if (o_state.retryAsked) {
    tryAgain(o_state, o_out);
    return;
  }
  o_state.phase = DEVICE_WATCH_PHASE_PAUSED;
  effect(o_out, io::StartTimer{DeviceWatchUpdate::PAUSE_TIMER, o_state.pause});
}

// The connection failed. i_reached: the channel opened, so the server runs.
// i_close: the channel is still open.
void fail(DeviceWatchState& o_state, base::Error i_error, const bool i_reached,
          const bool i_close, Outs& o_out) {
  if (i_close) {
    effect(o_out, io::Close{DeviceWatchUpdate::CHANNEL});
  }
  effect(o_out, io::CancelTimer{DeviceWatchUpdate::REPLY_TIMER});
  adb::StreamUpdate::stop(o_state.stream);
  if (!i_reached && o_state.mayStart && o_state.starter) {
    // One start, then one more try.
    IV_LOG_INFO("starting the adb server");
    o_state.mayStart = false;
    o_state.phase = DEVICE_WATCH_PHASE_STARTING;
    o_state.startOutput.clear();
    effect(o_out, io::Open{DeviceWatchUpdate::START_CHANNEL, *o_state.starter});
    effect(o_out, io::StartTimer{DeviceWatchUpdate::START_TIMER,
                                 o_state.times.serverStart});
    return;
  }
  report(o_state, std::move(i_error), o_out);
}

// The start failed: no devices until the next try.
void startFailed(DeviceWatchState& o_state, const std::string& i_why,
                 Outs& o_out) {
  std::string message = "cannot start the adb server: " + i_why;
  const auto words = o_state.startOutput.find_first_not_of(" \t\r\n");
  if (words != std::string::npos) {
    message += ": " + o_state.startOutput.substr(words);
    while (!message.empty() &&
           (message.back() == '\n' || message.back() == '\r' ||
            message.back() == ' ')) {
      message.pop_back();
    }
  }
  report(o_state, base::Error{base::ERROR_CODE_IO, std::move(message)}, o_out);
}

// An event of the process that starts the server.
void onStart(DeviceWatchState& o_state, ports::IoEvent& i_event, Outs& o_out) {
  if (o_state.phase != DEVICE_WATCH_PHASE_STARTING) {
    return;
  }
  if (const auto* const received = std::get_if<ports::Received>(&i_event)) {
    for (const std::byte byte : received->bytes) {
      o_state.startOutput.push_back(static_cast<char>(byte));
    }
    if (o_state.startOutput.size() > DeviceWatchUpdate::MOST_START_OUTPUT) {
      o_state.startOutput.erase(0U, o_state.startOutput.size() -
                                        DeviceWatchUpdate::MOST_START_OUTPUT);
    }
    return;
  }
  auto* const closed = std::get_if<ports::Closed>(&i_event);
  if (closed == nullptr) {
    return;
  }
  effect(o_out, io::CancelTimer{DeviceWatchUpdate::START_TIMER});
  if (closed->exitCode == 0) {
    IV_LOG_DEBUG("adb start-server finished");
    connect(o_state, o_out);
    return;
  }
  startFailed(o_state,
              closed->error ? closed->error->message
                            : std::format("adb start-server failed (exit {})",
                                          closed->exitCode.value_or(-1)),
              o_out);
}

void onEvent(DeviceWatchState& o_state, ports::IoEvent& i_event, Outs& o_out) {
  const uint32_t channel = std::visit(
      [](const auto& i_one) { return i_one.channel.local; }, i_event);
  if (channel == DeviceWatchUpdate::START_CHANNEL) {
    onStart(o_state, i_event, o_out);
    return;
  }
  const bool live = o_state.phase == DEVICE_WATCH_PHASE_CONNECTING ||
                    o_state.phase == DEVICE_WATCH_PHASE_FOLLOWING;
  if (!live) {
    return;  // of a connection that ended
  }
  const bool reached = o_state.stream.phase != adb::STREAM_PHASE_OPENING;
  std::visit(
      mvu::Overloaded{
          [&](const ports::Opened&) {
            adb::StreamStep step = adb::StreamUpdate::opened(o_state.stream);
            if (!step.send.empty()) {
              effect(o_out, io::Send{DeviceWatchUpdate::CHANNEL,
                                     std::move(step.send)});
            }
          },
          [&](const ports::Received& i_received) {
            adb::StreamStep step =
                adb::StreamUpdate::received(o_state.stream, i_received.bytes);
            if (!step.send.empty()) {
              effect(o_out, io::Send{DeviceWatchUpdate::CHANNEL,
                                     std::move(step.send)});
            }
            if (step.ended) {
              fail(o_state,
                   o_state.stream.error.value_or(base::Error{
                       base::ERROR_CODE_IO, "the adb server refused"}),
                   true, true, o_out);
              return;
            }
            if (step.opened) {
              effect(o_out, io::CancelTimer{DeviceWatchUpdate::REPLY_TIMER});
              o_state.phase = DEVICE_WATCH_PHASE_FOLLOWING;
            }
            if (step.data.empty()) {
              return;
            }
            const auto lists = o_state.decoder.feed(step.data);
            if (!lists) {
              fail(o_state, lists.error(), true, true, o_out);
              return;
            }
            if (*lists) {
              o_state.listed = true;
              // A retry asked for while all is well means nothing.
              o_state.retryAsked = false;
              o_out.emplace_back(snapshotOf(**lists));
            }
          },
          [](const ports::Sent&) {},
          [&](ports::Closed& i_closed) {
            adb::StreamUpdate::closed(o_state.stream,
                                      std::move(i_closed.error));
            fail(o_state,
                 o_state.stream.error.value_or(
                     base::Error{base::ERROR_CODE_IO,
                                 "the adb server closed the connection"}),
                 reached, false, o_out);
          },
      },
      i_event);
}

}  // namespace

DeviceWatchState DeviceWatchUpdate::initial(
    io::Reply<Msg> i_self, const AdbTimes& i_times,
    std::optional<ports::Process> i_starter) {
  DeviceWatchState state;
  state.self = std::move(i_self);
  state.times = i_times;
  state.starter = std::move(i_starter);
  state.pause = i_times.firstPause;
  return state;
}

mvu::Step<DeviceWatchState, DeviceWatchUpdate::Out> DeviceWatchUpdate::apply(
    State i_state, Msg&& i_msg) {
  Outs out;
  std::visit(
      mvu::Overloaded{
          [&](ports::IoEvent& i_event) { onEvent(i_state, i_event, out); },
          [&](const io::TimerFired& i_fired) {
            if (i_fired.timer == PAUSE_TIMER &&
                i_state.phase == DEVICE_WATCH_PHASE_PAUSED) {
              tryAgain(i_state, out);
            } else if (i_fired.timer == REPLY_TIMER &&
                       i_state.phase == DEVICE_WATCH_PHASE_CONNECTING) {
              const bool reached =
                  i_state.stream.phase != adb::STREAM_PHASE_OPENING;
              fail(i_state,
                   base::Error{base::ERROR_CODE_IO,
                               "the adb server did not answer"},
                   reached, true, out);
            } else if (i_fired.timer == START_TIMER &&
                       i_state.phase == DEVICE_WATCH_PHASE_STARTING) {
              effect(out, io::Close{START_CHANNEL});  // which ends it
              startFailed(i_state, "adb start-server did not finish", out);
            }
          },
          [&](const WatchDevices&) {
            if (i_state.phase == DEVICE_WATCH_PHASE_IDLE) {
              i_state.mayStart = true;
              connect(i_state, out);
            }
          },
          [&](const RetryDevices&) {
            i_state.retryAsked = true;
            if (i_state.phase == DEVICE_WATCH_PHASE_PAUSED) {
              effect(out, io::CancelTimer{PAUSE_TIMER});
              tryAgain(i_state, out);
            }
          },
      },
      i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::device
