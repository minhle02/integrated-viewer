#include "iv/logcat/capture/IngestUpdate.h"

#include <algorithm>
#include <utility>

#include "IngestTasks.h"
#include "iv/adb/ServiceName.h"
#include "iv/base/Log.h"
#include "iv/base/PathText.h"
#include "iv/logcat/capture/JoinFinder.h"
#include "iv/mvu/Overloaded.h"

namespace iv::logcat {
namespace {

using Out = IngestUpdate::Out;
using Outs = std::vector<Out>;

void effect(Outs& o_out, io::Effect i_effect) {
  o_out.emplace_back(std::move(i_effect));
}

void tell(Outs& o_out, IngestNews i_news) {
  o_out.emplace_back(std::move(i_news));
}

void submit(Outs& o_out, std::unique_ptr<ports::Task> i_task) {
  effect(o_out, io::Submit{io::EXECUTOR_ROLE_FILE, std::move(i_task)});
}

uint32_t timer(const IngestStream& i_stream,
               const IngestUpdate::TimerKind i_kind) {
  return IngestUpdate::timerOf(i_stream.capture, i_kind);
}

void startTimer(Outs& o_out, const IngestStream& i_stream,
                const IngestUpdate::TimerKind i_kind,
                const base::Clock::duration i_after) {
  effect(o_out, io::StartTimer{timer(i_stream, i_kind), i_after});
}

void cancelTimer(Outs& o_out, const IngestStream& i_stream,
                 const IngestUpdate::TimerKind i_kind) {
  effect(o_out, io::CancelTimer{timer(i_stream, i_kind)});
}

IngestStream* find(IngestState& o_state, const uint32_t i_capture) {
  const auto found =
      std::ranges::find(o_state.streams, i_capture, &IngestStream::capture);
  return found == o_state.streams.end() ? nullptr : &*found;
}

// The capture that a stream joins. Only a join asks for it.
ports::FileRef joinOf(const IngestStream& i_stream) {
  return i_stream.join.value_or(ports::FileRef{});
}

// Gives the file to a task.
std::unique_ptr<ports::TempFile> lease(IngestStream& o_stream) {
  o_stream.busy = true;
  return std::move(o_stream.file);
}

// What waits to be written.
size_t held(const IngestStream& i_stream) {
  return i_stream.lines.lines().size() + i_stream.lines.unfinished().size();
}

void closeChannel(IngestStream& o_stream, Outs& o_out) {
  if (o_stream.channelOpen) {
    effect(o_out, io::Close{o_stream.capture});
    o_stream.channelOpen = false;
    o_stream.paused = false;
  }
}

void pauseIfFull(IngestStream& o_stream, Outs& o_out) {
  if (!o_stream.paused && o_stream.channelOpen &&
      held(o_stream) >= IngestUpdate::HOLD_LIMIT) {
    effect(o_out, io::PauseRead{o_stream.capture});
    o_stream.paused = true;
  }
}

void resumeIfRoom(IngestStream& o_stream, Outs& o_out) {
  if (o_stream.paused && o_stream.channelOpen &&
      held(o_stream) < IngestUpdate::HOLD_LIMIT) {
    effect(o_out, io::ResumeRead{o_stream.capture});
    o_stream.paused = false;
  }
}

// Writes i_bytes, which leave the stream, with the next write after a while.
void write(const IngestState& i_state, IngestStream& o_stream,
           std::vector<std::byte> i_bytes, Outs& o_out) {
  o_stream.due = false;
  startTimer(o_out, o_stream, IngestUpdate::TIMER_KIND_WRITE,
             IngestUpdate::WRITE_EVERY);
  submit(o_out, std::make_unique<IngestWriteTask>(
                    i_state.self, o_stream.capture, lease(o_stream),
                    std::move(i_bytes)));
}

// Lets the file go: Ended comes once it is gone.
void release(const IngestState& i_state, IngestStream& o_stream, Outs& o_out) {
  closeChannel(o_stream, o_out);
  o_stream.phase = INGEST_PHASE_RELEASING;
  submit(o_out, std::make_unique<IngestReleaseTask>(
                    i_state.self, o_stream.capture, lease(o_stream)));
}

// Writes what may be written now. While closing, also the last line without
// its end, and then lets the file go.
void flush(const IngestState& i_state, IngestStream& o_stream, Outs& o_out) {
  if (o_stream.busy) {
    return;
  }
  if (o_stream.phase == INGEST_PHASE_FOLLOWING) {
    const std::span<const std::byte> lines = o_stream.lines.lines();
    if (!lines.empty() &&
        (o_stream.due || lines.size() >= IngestUpdate::WRITE_SIZE)) {
      std::vector<std::byte> bytes(lines.begin(), lines.end());
      o_stream.lines.takeLines();
      write(i_state, o_stream, std::move(bytes), o_out);
    }
    resumeIfRoom(o_stream, o_out);
  } else if (o_stream.phase == INGEST_PHASE_CLOSING) {
    std::vector<std::byte> bytes(o_stream.lines.lines().begin(),
                                 o_stream.lines.lines().end());
    const std::span<const std::byte> unfinished = o_stream.lines.unfinished();
    bytes.insert(bytes.end(), unfinished.begin(), unfinished.end());
    o_stream.lines = LineAssembler{};
    if (bytes.empty()) {
      release(i_state, o_stream, o_out);
    } else {
      write(i_state, o_stream, std::move(bytes), o_out);
    }
  }
}

// Copies the other capture: up to the first line if it was found there, else
// all its whole lines.
void copyJoin(const IngestState& i_state, IngestStream& o_stream, Outs& o_out) {
  o_stream.phase = INGEST_PHASE_COPYING;
  if (o_stream.lookWaits) {
    cancelTimer(o_out, o_stream, IngestUpdate::TIMER_KIND_LOOK);
    o_stream.lookWaits = false;
  }
  cancelTimer(o_out, o_stream, IngestUpdate::TIMER_KIND_PATIENCE);
  const std::optional<uint64_t> end =
      o_stream.firstLine.empty() ? std::nullopt : o_stream.at;
  submit(o_out, std::make_unique<IngestCopyTask>(
                    i_state.self, o_stream.capture, lease(o_stream),
                    *i_state.store, joinOf(o_stream), end));
}

void look(const IngestState& i_state, IngestStream& o_stream, Outs& o_out) {
  o_stream.busy = true;
  submit(o_out, std::make_unique<IngestLookTask>(
                    i_state.self, o_stream.capture, *i_state.store,
                    joinOf(o_stream), o_stream.firstLine, o_stream.seen));
}

// The device gives no more: asked to stop, or its log ended.
void deviceDone(const IngestState& i_state, IngestStream& o_stream,
                Outs& o_out) {
  o_stream.deviceEnded = true;
  switch (o_stream.phase) {
    case INGEST_PHASE_HOLDING:
      // No first line: nothing follows the copy, so nothing can be missing.
      copyJoin(i_state, o_stream, o_out);
      break;
    case INGEST_PHASE_LOOKING:
      // A look that runs copies when it ends.
      if (!o_stream.busy) {
        copyJoin(i_state, o_stream, o_out);
      }
      break;
    case INGEST_PHASE_FOLLOWING:
      o_stream.phase = INGEST_PHASE_CLOSING;
      flush(i_state, o_stream, o_out);
      break;
    default:
      break;  // a copy goes on, and ends it
  }
}

// The log could not be opened. A join still copies the other capture.
void openFailed(const IngestState& i_state, IngestStream& o_stream,
                base::Error i_error, Outs& o_out) {
  cancelTimer(o_out, o_stream, IngestUpdate::TIMER_KIND_REPLY);
  closeChannel(o_stream, o_out);
  if (!o_stream.cancelled) {
    IV_LOG_WARNING("cannot open logcat on device {}: {}", o_stream.serial,
                   i_error.message);
    o_stream.error = std::move(i_error);
  }
  o_stream.deviceEnded = true;
  if (o_stream.join) {
    o_stream.alone = true;
    copyJoin(i_state, o_stream, o_out);
  } else {
    release(i_state, o_stream, o_out);
  }
}

void onData(const IngestState& i_state, IngestStream& o_stream,
            const std::span<const std::byte> i_bytes, Outs& o_out) {
  if (i_bytes.empty()) {
    return;
  }
  o_stream.lines.add(i_bytes);
  if (o_stream.phase == INGEST_PHASE_HOLDING) {
    const std::span<const std::byte> first =
        JoinFinder::firstLine(o_stream.lines.lines());
    if (!first.empty()) {
      IV_LOG_INFO("capture {} joins {}", o_stream.capture,
                  base::PathText::utf8(joinOf(o_stream).path));
      o_stream.firstLine.assign(first.begin(), first.end());
      o_stream.phase = INGEST_PHASE_LOOKING;
      startTimer(o_out, o_stream, IngestUpdate::TIMER_KIND_PATIENCE,
                 IngestUpdate::LOOK_PATIENCE);
      look(i_state, o_stream, o_out);
    }
  } else if (o_stream.phase == INGEST_PHASE_FOLLOWING) {
    flush(i_state, o_stream, o_out);
  }
  pauseIfFull(o_stream, o_out);
}

// The channel closed by itself: the adb server or the device ended it.
void onClosed(const IngestState& i_state, IngestStream& o_stream,
              ports::Closed& i_closed, Outs& o_out) {
  o_stream.channelOpen = false;
  o_stream.paused = false;
  if (o_stream.phase == INGEST_PHASE_OPENING) {
    adb::StreamUpdate::closed(o_stream.stream, std::move(i_closed.error));
    openFailed(
        i_state, o_stream,
        o_stream.stream.error.value_or(base::Error{
            base::ERROR_CODE_IO, "the adb server closed the connection"}),
        o_out);
    return;
  }
  if (!o_stream.cancelled) {
    if (i_closed.error) {
      IV_LOG_WARNING("device {} read failed, capture {}: {}", o_stream.serial,
                     o_stream.capture, i_closed.error->message);
      o_stream.error = std::move(i_closed.error);
    } else {
      IV_LOG_WARNING("device {} log ended, capture {}", o_stream.serial,
                     o_stream.capture);
      o_stream.error =
          base::Error{base::ERROR_CODE_IO, "the device's log ended"};
    }
  }
  deviceDone(i_state, o_stream, o_out);
}

void onEvent(IngestState& o_state, ports::IoEvent& i_event, Outs& o_out) {
  const uint32_t capture = std::visit(
      [](const auto& i_one) { return i_one.channel.local; }, i_event);
  IngestStream* const stream = find(o_state, capture);
  if (stream == nullptr || !stream->channelOpen) {
    return;
  }
  std::visit(
      mvu::Overloaded{
          [&](const ports::Opened&) {
            adb::StreamStep step = adb::StreamUpdate::opened(stream->stream);
            if (!step.send.empty()) {
              effect(o_out, io::Send{capture, std::move(step.send)});
            }
          },
          [&](const ports::Received& i_received) {
            const bool opening = stream->phase == INGEST_PHASE_OPENING;
            adb::StreamStep step =
                adb::StreamUpdate::received(stream->stream, i_received.bytes);
            if (!step.send.empty()) {
              effect(o_out, io::Send{capture, std::move(step.send)});
            }
            if (step.ended) {
              openFailed(o_state, *stream,
                         stream->stream.error.value_or(base::Error{
                             base::ERROR_CODE_IO, "the adb server refused"}),
                         o_out);
              return;
            }
            if (opening && step.opened) {
              cancelTimer(o_out, *stream, IngestUpdate::TIMER_KIND_REPLY);
              tell(o_out, IngestStarted{capture});
              stream->phase =
                  stream->join ? INGEST_PHASE_HOLDING : INGEST_PHASE_FOLLOWING;
            }
            onData(o_state, *stream, step.data, o_out);
          },
          [](const ports::Sent&) {},
          [&](ports::Closed& i_closed) {
            onClosed(o_state, *stream, i_closed, o_out);
          },
      },
      i_event);
}

void onTimer(IngestState& o_state, const io::TimerFired& i_fired, Outs& o_out) {
  const uint32_t capture = i_fired.timer / IngestUpdate::TIMER_KIND_MAX;
  const auto kind = static_cast<IngestUpdate::TimerKind>(
      i_fired.timer % IngestUpdate::TIMER_KIND_MAX);
  IngestStream* const stream = find(o_state, capture);
  if (stream == nullptr) {
    return;
  }
  switch (kind) {
    case IngestUpdate::TIMER_KIND_WRITE:
      stream->due = true;
      flush(o_state, *stream, o_out);
      break;
    case IngestUpdate::TIMER_KIND_LOOK:
      stream->lookWaits = false;
      if (stream->phase == INGEST_PHASE_LOOKING) {
        look(o_state, *stream, o_out);
      }
      break;
    case IngestUpdate::TIMER_KIND_PATIENCE:
      stream->patienceOver = true;
      if (stream->phase == INGEST_PHASE_LOOKING && !stream->busy) {
        copyJoin(o_state, *stream, o_out);
      }
      break;
    case IngestUpdate::TIMER_KIND_REPLY:
      if (stream->phase == INGEST_PHASE_OPENING) {
        openFailed(
            o_state, *stream,
            base::Error{base::ERROR_CODE_IO, "the adb server did not answer"},
            o_out);
      }
      break;
    default:
      break;
  }
}

void onStart(IngestState& o_state, StartIngest& i_start, Outs& o_out) {
  IngestStream stream;
  stream.capture = i_start.capture;
  stream.serial = std::move(i_start.serial);
  stream.join = std::move(i_start.join);
  stream.busy = true;
  submit(o_out, std::make_unique<IngestMakeTask>(o_state.self, stream.capture,
                                                 *o_state.store));
  o_state.streams.push_back(std::move(stream));
}

void onCancel(IngestState& o_state, const CancelIngest& i_cancel, Outs& o_out) {
  IngestStream* const stream = find(o_state, i_cancel.capture);
  if (stream == nullptr || stream->cancelled) {
    return;
  }
  stream->cancelled = true;
  switch (stream->phase) {
    case INGEST_PHASE_MAKING:
      break;  // the file comes, and then the stream ends
    case INGEST_PHASE_OPENING:
      openFailed(o_state, *stream, base::Error{}, o_out);
      break;
    case INGEST_PHASE_HOLDING:
    case INGEST_PHASE_LOOKING:
    case INGEST_PHASE_COPYING:
    case INGEST_PHASE_FOLLOWING:
      closeChannel(*stream, o_out);
      deviceDone(o_state, *stream, o_out);
      break;
    default:
      break;  // ending already
  }
}

void onMade(IngestState& o_state, IngestFileMade& i_made, Outs& o_out) {
  IngestStream* const stream = find(o_state, i_made.capture);
  if (stream == nullptr) {
    return;
  }
  stream->busy = false;
  if (!i_made.file) {
    tell(o_out,
         IngestEnded{
             stream->capture, {0U, true}, std::move(i_made.file.error())});
    std::erase_if(o_state.streams, [&](const IngestStream& i_one) {
      return i_one.capture == i_made.capture;
    });
    return;
  }
  stream->file = std::move(*i_made.file);
  tell(o_out, IngestMade{stream->capture, stream->file->path()});
  if (stream->cancelled) {
    // Every stream has a file, and a join still copies the other capture.
    openFailed(o_state, *stream, base::Error{}, o_out);
    return;
  }
  stream->phase = INGEST_PHASE_OPENING;
  stream->stream =
      adb::StreamUpdate::start({adb::ServiceName::transport(stream->serial),
                                adb::ServiceName::logcat()});
  stream->channelOpen = true;
  effect(o_out, io::Open{stream->capture, ports::AdbServer{}});
  startTimer(o_out, *stream, IngestUpdate::TIMER_KIND_REPLY, o_state.reply);
}

void onWritten(IngestState& o_state, IngestWritten& i_written, Outs& o_out) {
  IngestStream* const stream = find(o_state, i_written.capture);
  if (stream == nullptr) {
    return;
  }
  stream->busy = false;
  stream->file = std::move(i_written.file);
  if (i_written.error) {
    IV_LOG_ERROR("cannot write capture {}: {}", stream->capture,
                 i_written.error->message);
    stream->error = std::move(i_written.error);
    release(o_state, *stream, o_out);
    return;
  }
  stream->size += i_written.count;
  tell(o_out, IngestGrew{stream->capture, {stream->size, false}});
  flush(o_state, *stream, o_out);
}

void onLooked(IngestState& o_state, const IngestLooked& i_looked, Outs& o_out) {
  IngestStream* const stream = find(o_state, i_looked.capture);
  if (stream == nullptr || stream->phase != INGEST_PHASE_LOOKING) {
    return;
  }
  stream->busy = false;
  stream->seen = i_looked.seen;
  stream->at = i_looked.at;
  if (stream->at || stream->deviceEnded || stream->patienceOver) {
    copyJoin(o_state, *stream, o_out);
    return;
  }
  // The device is read meanwhile, so that it does not wait for this.
  stream->lookWaits = true;
  startTimer(o_out, *stream, IngestUpdate::TIMER_KIND_LOOK,
             IngestUpdate::LOOK_EVERY);
}

void onCopied(IngestState& o_state, IngestCopied& i_copied, Outs& o_out) {
  IngestStream* const stream = find(o_state, i_copied.capture);
  if (stream == nullptr) {
    return;
  }
  stream->busy = false;
  stream->file = std::move(i_copied.file);
  stream->size += i_copied.count;
  if (i_copied.count > 0U) {
    tell(o_out, IngestGrew{stream->capture, {stream->size, false}});
  }
  if (!i_copied.copied) {
    stream->error = std::move(i_copied.copied.error());
    release(o_state, *stream, o_out);
    return;
  }
  const bool whole = *i_copied.copied;
  const bool found = stream->alone || stream->firstLine.empty() || stream->at;
  const JoinState state = whole && found ? JOIN_STATE_JOINED : JOIN_STATE_GAP;
  if (state == JOIN_STATE_GAP) {
    IV_LOG_WARNING(
        "capture {}: its first line is not in {}, lines may be missing",
        stream->capture, base::PathText::utf8(joinOf(*stream).path));
  }
  tell(o_out, IngestJoined{stream->capture, state});
  if (stream->alone) {
    release(o_state, *stream, o_out);
    return;
  }
  // What is held, from the first line on: the dividers before it are already
  // in the other capture.
  const std::span<const std::byte> lines = stream->lines.lines();
  const std::span<const std::byte> from = JoinFinder::firstLine(lines);
  std::vector<std::byte> bytes;
  if (!from.empty()) {
    const auto skip = static_cast<size_t>(from.data() - lines.data());
    bytes.assign(lines.begin() + static_cast<std::ptrdiff_t>(skip),
                 lines.end());
  }
  stream->lines.takeLines();
  stream->phase =
      stream->deviceEnded ? INGEST_PHASE_CLOSING : INGEST_PHASE_FOLLOWING;
  if (bytes.empty()) {
    flush(o_state, *stream, o_out);
  } else {
    write(o_state, *stream, std::move(bytes), o_out);
  }
}

void onReleased(IngestState& o_state, const IngestReleased& i_released,
                Outs& o_out) {
  IngestStream* const stream = find(o_state, i_released.capture);
  if (stream == nullptr) {
    return;
  }
  stream->busy = false;
  for (uint32_t kind = 0U; kind < IngestUpdate::TIMER_KIND_MAX; ++kind) {
    cancelTimer(o_out, *stream, static_cast<IngestUpdate::TimerKind>(kind));
  }
  tell(o_out,
       IngestEnded{
           stream->capture, {stream->size, true}, std::move(stream->error)});
  std::erase_if(o_state.streams, [&](const IngestStream& i_one) {
    return i_one.capture == i_released.capture;
  });
}

}  // namespace

uint32_t IngestUpdate::timerOf(const uint32_t i_capture,
                               const TimerKind i_kind) {
  return i_capture * TIMER_KIND_MAX + i_kind;
}

IngestState IngestUpdate::initial(io::Reply<Msg> i_self,
                                  ports::TempFileStore& o_store,
                                  const std::chrono::milliseconds i_reply) {
  IngestState state;
  state.self = std::move(i_self);
  state.store = &o_store;
  state.reply = i_reply;
  return state;
}

mvu::Step<IngestState, IngestUpdate::Out> IngestUpdate::apply(State i_state,
                                                              Msg&& i_msg) {
  Outs out;
  std::visit(
      mvu::Overloaded{
          [&](ports::IoEvent& i_event) { onEvent(i_state, i_event, out); },
          [&](const io::TimerFired& i_fired) {
            onTimer(i_state, i_fired, out);
          },
          [&](StartIngest& i_start) { onStart(i_state, i_start, out); },
          [&](const CancelIngest& i_cancel) {
            onCancel(i_state, i_cancel, out);
          },
          [&](IngestFileMade& i_made) { onMade(i_state, i_made, out); },
          [&](IngestWritten& i_written) { onWritten(i_state, i_written, out); },
          [&](const IngestLooked& i_looked) {
            onLooked(i_state, i_looked, out);
          },
          [&](IngestCopied& i_copied) { onCopied(i_state, i_copied, out); },
          [&](const IngestReleased& i_released) {
            onReleased(i_state, i_released, out);
          },
      },
      i_msg);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::logcat
