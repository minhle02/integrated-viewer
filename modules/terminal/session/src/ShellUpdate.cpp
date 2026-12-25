#include "iv/terminal/session/ShellUpdate.h"

#include <algorithm>
#include <charconv>
#include <span>
#include <sstream>
#include <string_view>
#include <system_error>
#include <utility>

#include "iv/adb/ServiceName.h"
#include "iv/base/Log.h"
#include "iv/mvu/Overloaded.h"

namespace iv::terminal {
namespace {

using Out = ShellUpdate::Out;
using Outs = std::vector<Out>;

constexpr size_t LENGTH_DIGITS = 4U;
constexpr std::string_view OKAY = "OKAY";
constexpr std::string_view FEATURE_SHELL_V2 = "shell_v2";
constexpr std::string_view RESTARTING = "restarting";
constexpr const char* NO_SHELL_V2 =
    "This device has no shell protocol 2 (Android 7 or later)";
constexpr const char* CONNECTION_ENDED = "The connection to the device ended";
constexpr const char* NO_ANSWER = "the adb server did not answer";

void effect(Outs& o_out, io::Effect i_effect) {
  o_out.emplace_back(std::move(i_effect));
}

void tell(Outs& o_out, ShellEvent i_event) {
  o_out.emplace_back(ShellNews(std::move(i_event)));
}

void send(Outs& o_out, const uint32_t i_channel,
          std::vector<std::byte> i_bytes) {
  if (!i_bytes.empty()) {
    effect(o_out, io::Send{i_channel, std::move(i_bytes)});
  }
}

void append(std::string& o_text, const std::span<const std::byte> i_bytes) {
  for (const std::byte byte : i_bytes) {
    o_text.push_back(static_cast<char>(byte));
  }
}

std::string trimmed(const std::string& i_text) {
  const size_t first = i_text.find_first_not_of(" \t\r\n");
  if (first == std::string::npos) {
    return {};
  }
  const size_t last = i_text.find_last_not_of(" \t\r\n");
  return i_text.substr(first, last - first + 1U);
}

// The length that starts a text of the server, if all its digits are there.
std::optional<size_t> lengthOf(const std::string& i_text) {
  if (i_text.size() < LENGTH_DIGITS) {
    return std::nullopt;
  }
  size_t size = 0U;
  const auto parsed =
      std::from_chars(i_text.data(), i_text.data() + LENGTH_DIGITS, size, 16);
  if (parsed.ec != std::errc()) {
    return std::nullopt;
  }
  return size;
}

// The features in a whole answer, or nothing if more must come.
std::optional<std::vector<std::string>> featuresOf(const std::string& i_text) {
  const std::optional<size_t> size = lengthOf(i_text);
  if (!size || i_text.size() < LENGTH_DIGITS + *size) {
    return std::nullopt;
  }
  std::vector<std::string> out;
  std::istringstream list(i_text.substr(LENGTH_DIGITS, *size));
  std::string name;
  while (std::getline(list, name, ',')) {
    name = trimmed(name);
    if (!name.empty()) {
      out.push_back(std::move(name));
    }
  }
  return out;
}

std::vector<std::byte> stdinOf(const std::string& i_bytes) {
  return adb::ShellPacket::encode(adb::SHELL_PACKET_ID_STDIN,
                                  std::as_bytes(std::span(i_bytes)));
}

// The channel that the shell uses now.
uint32_t shellChannel(const ShellState& i_state) {
  return i_state.stage == SHELL_STAGE_FEATURES ? ShellUpdate::CHANNEL_FEATURES
                                               : ShellUpdate::CHANNEL_SHELL;
}

void closeUser(ShellState& o_state, Outs& o_out) {
  if (o_state.userOpen) {
    effect(o_out, io::Close{ShellUpdate::CHANNEL_USER});
    effect(o_out, io::CancelTimer{ShellUpdate::TIMER_USER});
    o_state.userOpen = false;
  }
}

// Ends the shell, with i_end as its last event.
void endShell(ShellState& o_state, Ended i_end, Outs& o_out) {
  if (o_state.stage == SHELL_STAGE_IDLE) {
    return;
  }
  effect(o_out, io::Close{shellChannel(o_state)});
  effect(o_out, io::CancelTimer{ShellUpdate::TIMER_REPLY});
  effect(o_out, io::CancelTimer{ShellUpdate::TIMER_RESIZE});
  closeUser(o_state, o_out);
  o_state.stage = SHELL_STAGE_IDLE;
  o_state.input.clear();
  o_state.size.reset();
  o_state.sizeWaits = false;
  o_state.paused = false;
  o_state.packets = adb::ShellPacketReader{};
  tell(o_out, i_end);
}

void failShell(ShellState& o_state, base::Error i_error, Outs& o_out) {
  IV_LOG_WARNING("the shell of device {} ended: {}", o_state.request.serial,
                 i_error.message);
  endShell(o_state,
           Ended{o_state.request.ticket, std::nullopt, std::move(i_error)},
           o_out);
}

void sendSize(ShellState& o_state, const uint16_t i_cols, const uint16_t i_rows,
              Outs& o_out) {
  send(o_out, ShellUpdate::CHANNEL_SHELL,
       adb::ShellPacket::windowSize(i_cols, i_rows));
  o_state.sizeWaits = true;
  effect(o_out,
         io::StartTimer{ShellUpdate::TIMER_RESIZE, o_state.times.resizeGap});
}

// The shell is open: its size, the keys that waited, and "id -u".
void shellOpened(ShellState& o_state, Outs& o_out) {
  o_state.stage = SHELL_STAGE_OPEN;
  effect(o_out, io::CancelTimer{ShellUpdate::TIMER_REPLY});
  const auto [cols, rows] = o_state.size.value_or(
      std::pair{o_state.request.cols, o_state.request.rows});
  o_state.size.reset();
  sendSize(o_state, cols, rows, o_out);
  if (!o_state.input.empty()) {
    send(o_out, ShellUpdate::CHANNEL_SHELL, stdinOf(o_state.input));
    o_state.input.clear();
  }
  if (o_state.feedFull) {
    effect(o_out, io::PauseRead{ShellUpdate::CHANNEL_SHELL});
    o_state.paused = true;
  }
  tell(o_out, Started{o_state.request.ticket});

  o_state.userStream = adb::StreamUpdate::start(
      {adb::ServiceName::transport(o_state.request.serial),
       adb::ServiceName::shell("id -u")});
  o_state.userText.clear();
  o_state.userOpen = true;
  effect(o_out, io::Open{ShellUpdate::CHANNEL_USER, ports::AdbServer{}});
  effect(o_out, io::StartTimer{ShellUpdate::TIMER_USER, o_state.times.user});
}

// What the shell wrote: output, and maybe its exit.
void shellData(ShellState& o_state, const std::span<const std::byte> i_bytes,
               Outs& o_out) {
  o_state.packets.feed(i_bytes);
  while (auto packet = o_state.packets.next()) {
    if (packet->id == adb::SHELL_PACKET_ID_EXIT) {
      const uint8_t code = packet->data.empty()
                               ? uint8_t{0}
                               : static_cast<uint8_t>(packet->data[0]);
      endShell(o_state, Ended{o_state.request.ticket, code, std::nullopt},
               o_out);
      return;
    }
    // A pty sends stderr as stdout.
    if ((packet->id == adb::SHELL_PACKET_ID_STDOUT ||
         packet->id == adb::SHELL_PACKET_ID_STDERR) &&
        !packet->data.empty()) {
      o_out.emplace_back(ShellNews(
          ShellOutput{o_state.request.ticket, std::move(packet->data)}));
    }
  }
}

void onFeatures(ShellState& o_state, ports::IoEvent& i_event, Outs& o_out) {
  if (auto* const received = std::get_if<ports::Received>(&i_event)) {
    adb::StreamStep step =
        adb::StreamUpdate::received(o_state.stream, received->bytes);
    if (step.ended) {
      failShell(o_state,
                o_state.stream.error.value_or(
                    base::Error{base::ERROR_CODE_IO, NO_ANSWER}),
                o_out);
      return;
    }
    send(o_out, ShellUpdate::CHANNEL_FEATURES, std::move(step.send));
    append(o_state.features, step.data);
    const auto features = featuresOf(o_state.features);
    if (!features) {
      return;
    }
    if (std::ranges::find(*features, FEATURE_SHELL_V2) == features->end()) {
      failShell(o_state, base::Error{base::ERROR_CODE_NOT_FOUND, NO_SHELL_V2},
                o_out);
      return;
    }
    effect(o_out, io::Close{ShellUpdate::CHANNEL_FEATURES});
    o_state.stage = SHELL_STAGE_OPENING;
    o_state.stream = adb::StreamUpdate::start(
        {adb::ServiceName::transport(o_state.request.serial),
         adb::ServiceName::shellPty(ShellUpdate::TERM)});
    effect(o_out, io::Open{ShellUpdate::CHANNEL_SHELL, ports::AdbServer{}});
    effect(o_out,
           io::StartTimer{ShellUpdate::TIMER_REPLY, o_state.times.reply});
  } else if (std::holds_alternative<ports::Opened>(i_event)) {
    send(o_out, ShellUpdate::CHANNEL_FEATURES,
         adb::StreamUpdate::opened(o_state.stream).send);
  } else if (auto* const closed = std::get_if<ports::Closed>(&i_event)) {
    adb::StreamUpdate::closed(o_state.stream, std::move(closed->error));
    failShell(o_state,
              o_state.stream.error.value_or(base::Error{
                  base::ERROR_CODE_IO,
                  "the adb server's list of features is not whole"}),
              o_out);
  }
}

void onShell(ShellState& o_state, ports::IoEvent& i_event, Outs& o_out) {
  if (auto* const received = std::get_if<ports::Received>(&i_event)) {
    const bool opening = o_state.stage == SHELL_STAGE_OPENING;
    adb::StreamStep step =
        adb::StreamUpdate::received(o_state.stream, received->bytes);
    if (step.ended) {
      failShell(o_state,
                o_state.stream.error.value_or(
                    base::Error{base::ERROR_CODE_IO, NO_ANSWER}),
                o_out);
      return;
    }
    send(o_out, ShellUpdate::CHANNEL_SHELL, std::move(step.send));
    if (opening && step.opened) {
      shellOpened(o_state, o_out);
    }
    if (o_state.stage == SHELL_STAGE_OPEN) {
      shellData(o_state, step.data, o_out);
    }
  } else if (std::holds_alternative<ports::Opened>(i_event)) {
    send(o_out, ShellUpdate::CHANNEL_SHELL,
         adb::StreamUpdate::opened(o_state.stream).send);
  } else if (auto* const closed = std::get_if<ports::Closed>(&i_event)) {
    if (o_state.stage == SHELL_STAGE_OPENING) {
      adb::StreamUpdate::closed(o_state.stream, std::move(closed->error));
      failShell(o_state,
                o_state.stream.error.value_or(
                    base::Error{base::ERROR_CODE_IO, CONNECTION_ENDED}),
                o_out);
      return;
    }
    failShell(o_state,
              closed->error.value_or(
                  base::Error{base::ERROR_CODE_IO, CONNECTION_ENDED}),
              o_out);
  }
}

void onUser(ShellState& o_state, ports::IoEvent& i_event, Outs& o_out) {
  if (!o_state.userOpen) {
    return;
  }
  if (auto* const received = std::get_if<ports::Received>(&i_event)) {
    adb::StreamStep step =
        adb::StreamUpdate::received(o_state.userStream, received->bytes);
    if (step.ended) {
      closeUser(o_state, o_out);
      return;
    }
    send(o_out, ShellUpdate::CHANNEL_USER, std::move(step.send));
    append(o_state.userText, step.data);
  } else if (std::holds_alternative<ports::Opened>(i_event)) {
    send(o_out, ShellUpdate::CHANNEL_USER,
         adb::StreamUpdate::opened(o_state.userStream).send);
  } else if (std::holds_alternative<ports::Closed>(i_event)) {
    const bool whole = adb::StreamUpdate::isOpen(o_state.userStream);
    o_state.userOpen = false;
    effect(o_out, io::CancelTimer{ShellUpdate::TIMER_USER});
    const std::string& text = o_state.userText;
    const size_t digits = text.find_first_not_of("0123456789");
    if (whole && !text.empty() && digits != 0U) {
      tell(o_out,
           UserKnown{o_state.request.ticket, text.substr(0U, digits) == "0"});
    }
  }
}

// The restarts of the daemon.

void closeAdbd(const ShellState& i_state, Outs& o_out) {
  if (i_state.adbd == ADBD_PHASE_ASKING) {
    effect(o_out, io::Close{ShellUpdate::CHANNEL_ADBD});
  } else if (i_state.adbd != ADBD_PHASE_IDLE) {
    effect(o_out, io::Close{ShellUpdate::CHANNEL_WAIT});
  }
  effect(o_out, io::CancelTimer{ShellUpdate::TIMER_ADBD});
}

void nextJob(ShellState& o_state, Outs& o_out);

// The restart that runs ends, with i_error if it failed.
void jobDone(ShellState& o_state, std::optional<base::Error> i_error,
             const bool i_back, Outs& o_out) {
  const uint64_t ticket = o_state.jobs.front().ticket;
  o_state.adbd = ADBD_PHASE_IDLE;
  o_state.jobs.pop_front();
  if (i_error || i_back) {
    tell(o_out, AdbdBack{ticket, std::move(i_error)});
  }
  nextJob(o_state, o_out);
}

void failJob(ShellState& o_state, base::Error i_error, Outs& o_out) {
  closeAdbd(o_state, o_out);
  jobDone(o_state, std::move(i_error), false, o_out);
}

// Waits for the device to go, or to come back.
void waitFor(ShellState& o_state, const AdbdPhase i_phase, Outs& o_out) {
  const std::string& serial = o_state.jobs.front().serial;
  o_state.adbd = i_phase;
  o_state.adbdStream = adb::StreamUpdate::start(
      {i_phase == ADBD_PHASE_LEAVING
           ? adb::ServiceName::waitForDisconnect(serial)
           : adb::ServiceName::waitForDevice(serial)});
  o_state.adbdText.clear();
  effect(o_out, io::Open{ShellUpdate::CHANNEL_WAIT, ports::AdbServer{}});
  effect(o_out,
         io::StartTimer{ShellUpdate::TIMER_ADBD, i_phase == ADBD_PHASE_LEAVING
                                                     ? o_state.times.disconnect
                                                     : o_state.times.back});
}

void nextJob(ShellState& o_state, Outs& o_out) {
  if (o_state.adbd != ADBD_PHASE_IDLE || o_state.jobs.empty()) {
    return;
  }
  const ShellRestartAdbd& job = o_state.jobs.front();
  o_state.adbd = ADBD_PHASE_ASKING;
  o_state.adbdStream = adb::StreamUpdate::start(
      {adb::ServiceName::transport(job.serial),
       job.user == ports::ADBD_USER_ROOT ? adb::ServiceName::root()
                                         : adb::ServiceName::unroot()});
  o_state.adbdText.clear();
  effect(o_out, io::Open{ShellUpdate::CHANNEL_ADBD, ports::AdbServer{}});
  effect(o_out, io::StartTimer{ShellUpdate::TIMER_ADBD, o_state.times.answer});
}

// The daemon answered, and closed the connection, or the time ran out.
void answered(ShellState& o_state, Outs& o_out) {
  effect(o_out, io::CancelTimer{ShellUpdate::TIMER_ADBD});
  const std::string text = trimmed(o_state.adbdText);
  const bool restarting = text.starts_with(RESTARTING);
  tell(o_out, AdbdAnswer{o_state.jobs.front().ticket, text, restarting});
  if (!restarting) {
    jobDone(o_state, std::nullopt, false, o_out);
    return;
  }
  waitFor(o_state, ADBD_PHASE_LEAVING, o_out);
}

// The wait of the server is over: the device went, or came back.
void waited(ShellState& o_state, Outs& o_out) {
  effect(o_out, io::Close{ShellUpdate::CHANNEL_WAIT});
  effect(o_out, io::CancelTimer{ShellUpdate::TIMER_ADBD});
  if (o_state.adbd == ADBD_PHASE_LEAVING) {
    waitFor(o_state, ADBD_PHASE_COMING, o_out);
  } else {
    jobDone(o_state, std::nullopt, true, o_out);
  }
}

void onAdbd(ShellState& o_state, ports::IoEvent& i_event, Outs& o_out) {
  if (o_state.adbd != ADBD_PHASE_ASKING) {
    return;
  }
  if (auto* const received = std::get_if<ports::Received>(&i_event)) {
    adb::StreamStep step =
        adb::StreamUpdate::received(o_state.adbdStream, received->bytes);
    if (step.ended) {
      failJob(o_state,
              o_state.adbdStream.error.value_or(
                  base::Error{base::ERROR_CODE_IO, NO_ANSWER}),
              o_out);
      return;
    }
    send(o_out, ShellUpdate::CHANNEL_ADBD, std::move(step.send));
    append(o_state.adbdText, step.data);
  } else if (std::holds_alternative<ports::Opened>(i_event)) {
    send(o_out, ShellUpdate::CHANNEL_ADBD,
         adb::StreamUpdate::opened(o_state.adbdStream).send);
  } else if (auto* const closed = std::get_if<ports::Closed>(&i_event)) {
    if (!adb::StreamUpdate::isOpen(o_state.adbdStream)) {
      adb::StreamUpdate::closed(o_state.adbdStream, std::move(closed->error));
      effect(o_out, io::CancelTimer{ShellUpdate::TIMER_ADBD});
      jobDone(o_state,
              o_state.adbdStream.error.value_or(
                  base::Error{base::ERROR_CODE_IO, CONNECTION_ENDED}),
              false, o_out);
      return;
    }
    answered(o_state, o_out);
  }
}

void onWait(ShellState& o_state, ports::IoEvent& i_event, Outs& o_out) {
  if (o_state.adbd != ADBD_PHASE_LEAVING && o_state.adbd != ADBD_PHASE_COMING) {
    return;
  }
  if (auto* const received = std::get_if<ports::Received>(&i_event)) {
    adb::StreamStep step =
        adb::StreamUpdate::received(o_state.adbdStream, received->bytes);
    if (step.ended) {
      failJob(o_state,
              o_state.adbdStream.error.value_or(
                  base::Error{base::ERROR_CODE_IO, NO_ANSWER}),
              o_out);
      return;
    }
    send(o_out, ShellUpdate::CHANNEL_WAIT, std::move(step.send));
    append(o_state.adbdText, step.data);
    if (o_state.adbdText.size() < OKAY.size()) {
      return;
    }
    if (!o_state.adbdText.starts_with(OKAY)) {
      failJob(o_state,
              base::Error{base::ERROR_CODE_IO,
                          "the adb server did not say that it waited"},
              o_out);
      return;
    }
    waited(o_state, o_out);
  } else if (std::holds_alternative<ports::Opened>(i_event)) {
    send(o_out, ShellUpdate::CHANNEL_WAIT,
         adb::StreamUpdate::opened(o_state.adbdStream).send);
  } else if (auto* const closed = std::get_if<ports::Closed>(&i_event)) {
    adb::StreamUpdate::closed(o_state.adbdStream, std::move(closed->error));
    effect(o_out, io::CancelTimer{ShellUpdate::TIMER_ADBD});
    jobDone(
        o_state,
        o_state.adbdStream.error.value_or(base::Error{
            base::ERROR_CODE_IO, "the adb server did not say that it waited"}),
        false, o_out);
  }
}

void onEvent(ShellState& o_state, ports::IoEvent& i_event, Outs& o_out) {
  const uint32_t channel = std::visit(
      [](const auto& i_one) { return i_one.channel.local; }, i_event);
  switch (channel) {
    case ShellUpdate::CHANNEL_FEATURES:
      if (o_state.stage == SHELL_STAGE_FEATURES) {
        onFeatures(o_state, i_event, o_out);
      }
      break;
    case ShellUpdate::CHANNEL_SHELL:
      if (o_state.stage == SHELL_STAGE_OPENING ||
          o_state.stage == SHELL_STAGE_OPEN) {
        onShell(o_state, i_event, o_out);
      }
      break;
    case ShellUpdate::CHANNEL_USER:
      onUser(o_state, i_event, o_out);
      break;
    case ShellUpdate::CHANNEL_ADBD:
      onAdbd(o_state, i_event, o_out);
      break;
    case ShellUpdate::CHANNEL_WAIT:
      onWait(o_state, i_event, o_out);
      break;
    default:
      break;
  }
}

void onTimer(ShellState& o_state, const io::TimerFired& i_fired, Outs& o_out) {
  switch (i_fired.timer) {
    case ShellUpdate::TIMER_REPLY:
      if (o_state.stage == SHELL_STAGE_FEATURES ||
          o_state.stage == SHELL_STAGE_OPENING) {
        failShell(o_state, base::Error{base::ERROR_CODE_IO, NO_ANSWER}, o_out);
      }
      break;
    case ShellUpdate::TIMER_RESIZE:
      o_state.sizeWaits = false;
      if (o_state.stage == SHELL_STAGE_OPEN && o_state.size) {
        const auto [cols, rows] = *o_state.size;
        o_state.size.reset();
        sendSize(o_state, cols, rows, o_out);
      }
      break;
    case ShellUpdate::TIMER_USER:
      closeUser(o_state, o_out);
      break;
    case ShellUpdate::TIMER_ADBD:
      if (o_state.adbd == ADBD_PHASE_ASKING) {
        // What came is the answer.
        effect(o_out, io::Close{ShellUpdate::CHANNEL_ADBD});
        answered(o_state, o_out);
      } else if (o_state.adbd == ADBD_PHASE_LEAVING) {
        // The device did not go: the daemon did not restart. Go on.
        effect(o_out, io::Close{ShellUpdate::CHANNEL_WAIT});
        waitFor(o_state, ADBD_PHASE_COMING, o_out);
      } else if (o_state.adbd == ADBD_PHASE_COMING) {
        failJob(o_state,
                base::Error{base::ERROR_CODE_IO,
                            "The device did not come back after the restart"},
                o_out);
      }
      break;
    default:
      break;
  }
}

void onStart(ShellState& o_state, ShellStart& i_start, Outs& o_out) {
  // The shell before ends as if asked to stop.
  endShell(o_state, Ended{o_state.request.ticket, std::nullopt, std::nullopt},
           o_out);
  o_state.request = std::move(i_start.request);
  o_state.stage = SHELL_STAGE_FEATURES;
  o_state.features.clear();
  o_state.stream = adb::StreamUpdate::start(
      {adb::ServiceName::features(o_state.request.serial)});
  effect(o_out, io::Open{ShellUpdate::CHANNEL_FEATURES, ports::AdbServer{}});
  effect(o_out, io::StartTimer{ShellUpdate::TIMER_REPLY, o_state.times.reply});
}

void onWrite(ShellState& o_state, const ShellWrite& i_write, Outs& o_out) {
  if (o_state.stage == SHELL_STAGE_IDLE || i_write.bytes.empty()) {
    return;
  }
  if (o_state.stage == SHELL_STAGE_OPEN) {
    send(o_out, ShellUpdate::CHANNEL_SHELL, stdinOf(i_write.bytes));
  } else {
    o_state.input += i_write.bytes;
  }
}

void onResize(ShellState& o_state, const ShellResize& i_resize, Outs& o_out) {
  if (o_state.stage == SHELL_STAGE_IDLE) {
    return;
  }
  if (o_state.stage == SHELL_STAGE_OPEN && !o_state.sizeWaits) {
    sendSize(o_state, i_resize.cols, i_resize.rows, o_out);
  } else {
    o_state.size = std::pair{i_resize.cols, i_resize.rows};
  }
}

void onFeed(ShellState& o_state, const bool i_full, Outs& o_out) {
  o_state.feedFull = i_full;
  if (o_state.stage != SHELL_STAGE_OPEN || o_state.paused == i_full) {
    return;
  }
  o_state.paused = i_full;
  if (i_full) {
    effect(o_out, io::PauseRead{ShellUpdate::CHANNEL_SHELL});
  } else {
    effect(o_out, io::ResumeRead{ShellUpdate::CHANNEL_SHELL});
  }
}

}  // namespace

ShellState ShellUpdate::initial(io::Reply<Msg> i_self,
                                const ShellTimes& i_times) {
  ShellState state;
  state.self = std::move(i_self);
  state.times = i_times;
  return state;
}

mvu::Step<ShellState, ShellUpdate::Out> ShellUpdate::apply(State i_state,
                                                           Msg&& i_msg) {
  Outs out;
  std::visit(
      mvu::Overloaded{
          [&](ports::IoEvent& i_event) { onEvent(i_state, i_event, out); },
          [&](const io::TimerFired& i_fired) {
            onTimer(i_state, i_fired, out);
          },
          [&](ShellStart& i_start) { onStart(i_state, i_start, out); },
          [&](const ShellStop&) {
            endShell(i_state,
                     Ended{i_state.request.ticket, std::nullopt, std::nullopt},
                     out);
          },
          [&](const ShellWrite& i_write) { onWrite(i_state, i_write, out); },
          [&](const ShellResize& i_resize) {
            onResize(i_state, i_resize, out);
          },
          [&](ShellRestartAdbd& i_restart) {
            i_state.jobs.push_back(std::move(i_restart));
            nextJob(i_state, out);
          },
          [&](const ShellFeedFull&) { onFeed(i_state, true, out); },
          [&](const ShellFeedRoom&) { onFeed(i_state, false, out); },
      },
      i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::terminal
