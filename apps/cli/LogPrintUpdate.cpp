#include "LogPrintUpdate.h"

#include <utility>

#include "iv/adb/ServiceName.h"
#include "iv/mvu/Overloaded.h"

namespace iv::cli {
namespace {

using Out = LogPrintUpdate::Out;
using Outs = std::vector<Out>;

// The effect is made in its place: GCC 14 warns (maybe-uninitialized), with no
// cause, when a whole io::Effect is moved into the list.
template <class T>
void effect(Outs& o_out, T i_effect) {
  o_out.emplace_back(std::in_place_type<io::Effect>, std::move(i_effect));
}

void send(Outs& o_out, std::vector<std::byte> i_bytes) {
  if (!i_bytes.empty()) {
    effect(o_out, io::Send{LogPrintUpdate::CHANNEL, std::move(i_bytes)});
  }
}

// The log ended now. i_close: the channel is still open.
void finish(LogPrintState& o_state, std::optional<base::Error> i_error,
            const bool i_close, Outs& o_out) {
  if (i_close) {
    effect(o_out, io::Close{LogPrintUpdate::CHANNEL});
  }
  effect(o_out, io::CancelTimer{LogPrintUpdate::REPLY_TIMER});
  adb::StreamUpdate::stop(o_state.stream);
  o_out.emplace_back(LogPrintEnd{std::move(i_error)});
}

bool live(const LogPrintState& i_state) {
  return i_state.started && i_state.stream.phase != adb::STREAM_PHASE_ENDED;
}

void onEvent(LogPrintState& o_state, ports::IoEvent& i_event, Outs& o_out) {
  if (!live(o_state)) {
    return;  // of a connection that ended
  }
  std::visit(
      mvu::Overloaded{
          [&](const ports::Opened&) {
            send(o_out, adb::StreamUpdate::opened(o_state.stream).send);
          },
          [&](const ports::Received& i_received) {
            adb::StreamStep step =
                adb::StreamUpdate::received(o_state.stream, i_received.bytes);
            send(o_out, std::move(step.send));
            if (step.ended) {
              finish(o_state,
                     o_state.stream.error.value_or(base::Error{
                         base::ERROR_CODE_IO, "the adb server refused"}),
                     true, o_out);
              return;
            }
            if (step.opened) {
              effect(o_out, io::CancelTimer{LogPrintUpdate::REPLY_TIMER});
            }
            if (!step.data.empty()) {
              o_out.emplace_back(LogPrintData{std::move(step.data)});
            }
          },
          [](const ports::Sent&) {},
          [&](ports::Closed& i_closed) {
            adb::StreamUpdate::closed(o_state.stream,
                                      std::move(i_closed.error));
            finish(o_state, o_state.stream.error, false, o_out);
          },
      },
      i_event);
}

}  // namespace

LogPrintState LogPrintUpdate::initial(io::Reply<Msg> i_self,
                                      const std::chrono::milliseconds i_reply) {
  LogPrintState state;
  state.self = std::move(i_self);
  state.reply = i_reply;
  return state;
}

mvu::Step<LogPrintState, LogPrintUpdate::Out> LogPrintUpdate::apply(
    State i_state, Msg&& i_msg) {
  Outs out;
  std::visit(
      mvu::Overloaded{
          [&](ports::IoEvent& i_event) { onEvent(i_state, i_event, out); },
          [&](const io::TimerFired& i_fired) {
            if (i_fired.timer == REPLY_TIMER && live(i_state) &&
                !adb::StreamUpdate::isOpen(i_state.stream)) {
              finish(i_state,
                     base::Error{base::ERROR_CODE_IO,
                                 "the adb server did not answer"},
                     true, out);
            }
          },
          [&](LogPrintStart& i_start) {
            if (i_state.started) {
              return;
            }
            i_state.started = true;
            i_state.stream = adb::StreamUpdate::start(
                {adb::ServiceName::transport(i_start.serial),
                 adb::ServiceName::logcat()});
            effect(out, io::Open{CHANNEL, ports::AdbServer{}});
            effect(out, io::StartTimer{REPLY_TIMER, i_state.reply});
          },
      },
      i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::cli
