#include "HubRunSteps.h"

#include <algorithm>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "HubTasks.h"
#include "iv/adb/ServiceName.h"
#include "iv/adb/SyncPush.h"
#include "iv/base/Log.h"
#include "iv/scrcpy/core/ControlCodec.h"
#include "iv/scrcpy/core/ServerArgs.h"

namespace iv::scrcpy {
namespace {

using Hub = MirrorHubUpdate;

// The permissions of the server file: its owner reads and writes it, others
// read it.
constexpr uint32_t SERVER_MODE = 0644U;

constexpr const char* NO_DECODER = "the video decoder is missing";
constexpr const char* NO_COPY_ANSWER = "the device did not answer to the copy";
constexpr const char* COPY_CUT = "the connection ended before the copy did";
constexpr const char* SERVER_GONE = "the server ended before it could start";
constexpr const char* CONNECTION_ENDED = "the connection to the device ended";

base::Error ioError(std::string i_message) {
  return {base::ERROR_CODE_IO, std::move(i_message)};
}

HubRun* runOf(MirrorHubState& o_state, const uint32_t i_mirror) {
  const auto found = o_state.mirrors.find(i_mirror);
  if (found == o_state.mirrors.end()) {
    return nullptr;
  }
  std::optional<HubRun>& run = found->second.run;
  return run ? &*run : nullptr;
}

// A run that is before its video channel holds the start, or waits for it.
bool holdsStart(const RunStage i_stage) {
  return i_stage == RUN_STAGE_QUEUED || i_stage == RUN_STAGE_PUSHING ||
         i_stage == RUN_STAGE_STARTING;
}

void openStream(HubOuts& o_out, adb::StreamState& o_stream,
                const uint32_t i_channel, std::vector<std::string> i_services) {
  o_stream = adb::StreamUpdate::start(std::move(i_services));
  HubBook::effect(o_out, io::Open{i_channel, ports::AdbServer{}});
}

void openSocket(HubOuts& o_out, HubRun& o_run, const uint32_t i_offset) {
  adb::StreamState& stream =
      i_offset == Hub::CHANNEL_VIDEO ? o_run.video : o_run.control;
  openStream(
      o_out, stream, o_run.base + i_offset,
      {adb::ServiceName::transport(o_run.request.serial),
       adb::ServiceName::localAbstract(ServerArgs::socketName(o_run.scid))});
}

// The head of the queue of starts copies its server.
void beginNextStart(MirrorHubState& o_state, HubOuts& o_out) {
  if (o_state.starts.empty()) {
    return;
  }
  const uint32_t mirror = o_state.starts.front();
  std::optional<HubRun>& slot = o_state.mirrors.at(mirror).run;
  if (!slot) {
    return;  // does not occur: a run leaves the queue when it ends
  }
  HubRun& run = *slot;
  run.stage = RUN_STAGE_PUSHING;
  HubBook::event(o_out, mirror,
                 PhaseChanged{run.request.ticket, MIRROR_STEP_PUSHING});
  openStream(o_out, run.push, run.base + Hub::CHANNEL_PUSH,
             {adb::ServiceName::transport(run.request.serial),
              adb::ServiceName::sync()});
  HubBook::effect(o_out, io::StartTimer{run.base + Hub::TIMER_LIMIT,
                                        o_state.times.copyLimit});
}

// The mirror no longer starts a server, or waits to.
void releaseStart(MirrorHubState& o_state, const uint32_t i_mirror,
                  HubOuts& o_out) {
  const bool wasFirst =
      !o_state.starts.empty() && o_state.starts.front() == i_mirror;
  std::erase(o_state.starts, i_mirror);
  if (wasFirst) {
    beginNextStart(o_state, o_out);
  }
}

void resetDecoder(MirrorHubState& o_state, const uint32_t i_mirror,
                  HubOuts& o_out) {
  HubMirror& mirror = o_state.mirrors.at(i_mirror);
  if (mirror.decoder == nullptr) {
    return;
  }
  if (mirror.decoderOut) {
    mirror.resetDue = true;
    return;
  }
  mirror.decoderOut = true;
  HubBook::effect(
      o_out,
      io::Submit{io::EXECUTOR_ROLE_CPU,
                 std::make_unique<DecodeTask>(
                     o_state.self, HubDecoded{i_mirror, 0U, {}},
                     *mirror.decoder, std::deque<ports::VideoPacket>{}, true)});
}

// Gives the decoder and the packets that wait to a task, if the decoder is
// home.
void leaseDecoder(MirrorHubState& o_state, const uint32_t i_mirror,
                  HubOuts& o_out) {
  HubMirror& mirror = o_state.mirrors.at(i_mirror);
  if (mirror.decoder == nullptr || mirror.decoderOut || !mirror.run ||
      mirror.run->waiting.empty()) {
    return;
  }
  mirror.decoderOut = true;
  HubBook::effect(
      o_out,
      io::Submit{
          io::EXECUTOR_ROLE_CPU,
          std::make_unique<DecodeTask>(
              o_state.self, HubDecoded{i_mirror, mirror.run->base, {}},
              *mirror.decoder, std::exchange(mirror.run->waiting, {}), false)});
}

// Closes all of the run's channels and timers, and gives its numbers back.
void closeRun(MirrorHubState& o_state, const HubRun& i_run, HubOuts& o_out) {
  for (const uint32_t channel : {Hub::CHANNEL_PUSH, Hub::CHANNEL_SERVER,
                                 Hub::CHANNEL_VIDEO, Hub::CHANNEL_CONTROL}) {
    HubBook::effect(o_out, io::Close{i_run.base + channel});
  }
  for (const uint32_t timer : {Hub::TIMER_LIMIT, Hub::TIMER_RETRY,
                               Hub::TIMER_GRACE, Hub::TIMER_WRITE}) {
    HubBook::effect(o_out, io::CancelTimer{i_run.base + timer});
  }
  HubBook::give(o_state, HUB_PART_RUN, i_run.base);
}

// Ends the run, with Stopped as its last news.
void endRun(MirrorHubState& o_state, const uint32_t i_mirror,
            std::optional<base::Error> i_error, HubOuts& o_out) {
  HubMirror& mirror = o_state.mirrors.at(i_mirror);
  if (!mirror.run) {
    return;
  }
  const HubRun& run = *mirror.run;
  closeRun(o_state, run, o_out);
  const uint64_t ticket = run.request.ticket;
  const bool heldStart = holdsStart(run.stage);
  if (i_error) {
    IV_LOG_WARNING("the mirror of device {} ended: {}", run.request.serial,
                   i_error->message);
  }
  mirror.run.reset();
  resetDecoder(o_state, i_mirror, o_out);
  HubBook::event(o_out, i_mirror, Stopped{ticket, std::move(i_error)});
  if (heldStart) {
    releaseStart(o_state, i_mirror, o_out);
  }
}

void failRun(MirrorHubState& o_state, const uint32_t i_mirror,
             std::string i_message, HubOuts& o_out) {
  endRun(o_state, i_mirror, ioError(std::move(i_message)), o_out);
}

// The server has ended, or the video has: the reason is what the server
// wrote, if it did.
void failWithReason(MirrorHubState& o_state, const uint32_t i_mirror,
                    const std::string& i_fallback, HubOuts& o_out) {
  const HubRun& run = *runOf(o_state, i_mirror);
  failRun(o_state, i_mirror, run.log.reason().value_or(i_fallback), o_out);
}

// The video ended. The server may still write why: it has logGrace to say it.
void waitLastWords(MirrorHubState& o_state, const uint32_t i_mirror,
                   std::string i_fallback, HubOuts& o_out) {
  HubRun& run = *runOf(o_state, i_mirror);
  if (run.log.isEnded()) {
    failWithReason(o_state, i_mirror, i_fallback, o_out);
    return;
  }
  run.stage = RUN_STAGE_LAST_WORDS;
  run.fallback = std::move(i_fallback);
  run.waiting.clear();
  HubBook::effect(o_out, io::Close{run.base + Hub::CHANNEL_VIDEO});
  HubBook::effect(o_out, io::Close{run.base + Hub::CHANNEL_CONTROL});
  for (const uint32_t timer :
       {Hub::TIMER_LIMIT, Hub::TIMER_RETRY, Hub::TIMER_WRITE}) {
    HubBook::effect(o_out, io::CancelTimer{run.base + timer});
  }
  HubBook::effect(o_out, io::StartTimer{run.base + Hub::TIMER_GRACE,
                                        o_state.times.logGrace});
}

void sendControl(const MirrorHubState& i_state, HubRun& o_run,
                 std::vector<std::byte> i_bytes, HubOuts& o_out) {
  HubBook::send(o_out, o_run.base + Hub::CHANNEL_CONTROL, std::move(i_bytes));
  if (o_run.controlQueued == 0U) {
    HubBook::effect(o_out, io::StartTimer{o_run.base + Hub::TIMER_WRITE,
                                          i_state.times.controlWrite});
  }
  ++o_run.controlQueued;
}

// Too many packets wait for the decoder: it is behind. They go up to the last
// key frame. With none, they all go, and the server is asked for a new video.
void trimWaiting(const MirrorHubState& i_state, HubRun& o_run, HubOuts& o_out) {
  if (o_run.waiting.size() <= Hub::MOST_WAITING_PACKETS) {
    return;
  }
  const auto key = std::ranges::find_if(
      o_run.waiting.rbegin(), o_run.waiting.rend(),
      [](const ports::VideoPacket& i_packet) { return i_packet.isKeyFrame; });
  const auto keyAt =
      key == o_run.waiting.rend()
          ? size_t{0}
          : static_cast<size_t>(std::distance(key, o_run.waiting.rend())) - 1U;
  if (keyAt > 0U) {
    IV_LOG_INFO("the decoder is behind: {} packets go, up to a key frame",
                keyAt);
    o_run.waiting.erase(
        o_run.waiting.begin(),
        o_run.waiting.begin() + static_cast<std::ptrdiff_t>(keyAt));
    return;
  }
  IV_LOG_INFO("the decoder is behind: {} packets go, and a new video is asked",
              o_run.waiting.size());
  o_run.waiting.clear();
  o_run.skipToKey = true;
  sendControl(i_state, o_run, ControlCodec::resetVideo(), o_out);
}

// The data of the video channel, once the control channel is open.
void onVideo(MirrorHubState& o_state, const uint32_t i_mirror,
             const std::span<const std::byte> i_bytes, HubOuts& o_out) {
  HubRun& run = *runOf(o_state, i_mirror);
  std::span<const std::byte> bytes = i_bytes;
  if (!run.intro.isDone()) {
    bytes = bytes.subspan(run.intro.feed(bytes));
    if (!run.intro.isDone()) {
      return;
    }
    if (run.intro.codecId() != StreamIntro::CODEC_H264) {
      failRun(o_state, i_mirror, "the device does not send H.264 video", o_out);
      return;
    }
  }
  auto units = run.reader.feed(bytes);
  if (!units) {
    endRun(o_state, i_mirror, std::move(units.error()), o_out);
    return;
  }
  for (Unit& unit : *units) {
    if (const auto* const session = std::get_if<Session>(&unit)) {
      if (session->width == 0U || session->height == 0U) {
        failRun(o_state, i_mirror, "the device sent a video of no size", o_out);
        return;
      }
      if (!run.started) {
        // The first size: the mirror has begun.
        run.started = true;
        run.width = session->width;
        run.height = session->height;
        HubBook::event(o_out, i_mirror,
                       Started{run.request.ticket, run.intro.deviceName(),
                               run.width, run.height});
      } else if (session->width != run.width || session->height != run.height) {
        run.width = session->width;
        run.height = session->height;
        HubBook::event(o_out, i_mirror,
                       VideoSized{run.request.ticket, run.width, run.height});
      }
      continue;
    }
    if (!run.started) {
      failRun(o_state, i_mirror, "unexpected packet (not a session header)",
              o_out);
      return;
    }
    Packet& packet = std::get<Packet>(unit);
    if (packet.isConfig) {
      if (auto info = SpsReader::read(packet.bytes)) {
        run.sps = std::move(*info);
      }
    }
    auto joined = run.joiner.join(std::move(packet));
    if (!joined || (run.skipToKey && !joined->isKeyFrame)) {
      continue;
    }
    run.skipToKey = false;
    ports::VideoPacket out;
    out.bytes = std::move(joined->bytes);
    out.pts = joined->pts;
    out.isKeyFrame = joined->isKeyFrame;
    out.codec = run.sps.codec;
    out.width = run.width;
    out.height = run.height;
    run.waiting.push_back(std::move(out));
  }
  trimWaiting(o_state, run, o_out);
  leaseDecoder(o_state, i_mirror, o_out);
}

// A connection to one of the server's sockets failed: its channel closes, and
// the run keeps the error.
void closeSocket(HubRun& o_run, const uint32_t i_offset, HubOuts& o_out) {
  const adb::StreamState& stream =
      i_offset == Hub::CHANNEL_VIDEO ? o_run.video : o_run.control;
  o_run.lastTry = stream.error.value_or(ioError("the connection was refused"));
  HubBook::effect(o_out, io::Close{o_run.base + i_offset});
}

// After closeSocket: the connection is tried again, unless the server has
// ended.
void retryConnect(MirrorHubState& o_state, const uint32_t i_mirror,
                  HubOuts& o_out) {
  const HubRun& run = *runOf(o_state, i_mirror);
  if (run.log.isEnded()) {
    failWithReason(o_state, i_mirror, SERVER_GONE, o_out);
    return;
  }
  HubBook::effect(o_out, io::StartTimer{run.base + Hub::TIMER_RETRY,
                                        o_state.times.retryPause});
}

void serverEnded(MirrorHubState& o_state, const uint32_t i_mirror,
                 HubOuts& o_out) {
  HubRun& run = *runOf(o_state, i_mirror);
  run.log.finish();
  switch (run.stage) {
    case RUN_STAGE_STARTING:
    case RUN_STAGE_CONTROL:
      failWithReason(o_state, i_mirror, SERVER_GONE, o_out);
      return;
    case RUN_STAGE_LAST_WORDS:
      failWithReason(o_state, i_mirror, run.fallback, o_out);
      return;
    default:
      return;  // the video tells the end
  }
}

void onPush(MirrorHubState& o_state, const uint32_t i_mirror,
            ports::IoEvent&& i_event, HubOuts& o_out) {
  HubRun& run = *runOf(o_state, i_mirror);
  if (std::holds_alternative<ports::Opened>(i_event)) {
    HubBook::send(o_out, run.base + Hub::CHANNEL_PUSH,
                  adb::StreamUpdate::opened(run.push).send);
    return;
  }
  if (auto* const closed = std::get_if<ports::Closed>(&i_event)) {
    adb::StreamUpdate::closed(run.push, std::move(closed->error));
    endRun(o_state, i_mirror, run.push.error.value_or(ioError(COPY_CUT)),
           o_out);
    return;
  }
  auto* const received = std::get_if<ports::Received>(&i_event);
  if (received == nullptr) {
    return;
  }
  adb::StreamStep step = adb::StreamUpdate::received(run.push, received->bytes);
  HubBook::send(o_out, run.base + Hub::CHANNEL_PUSH, std::move(step.send));
  if (step.ended) {
    endRun(o_state, i_mirror, run.push.error.value_or(ioError(COPY_CUT)),
           o_out);
    return;
  }
  if (step.opened) {
    HubBook::send(o_out, run.base + Hub::CHANNEL_PUSH,
                  adb::SyncPush::encode(ServerArgs::REMOTE_PATH, SERVER_MODE,
                                        *o_state.server, run.modified));
  }
  run.pushAnswer.insert(run.pushAnswer.end(), step.data.begin(),
                        step.data.end());
  const auto answer = adb::SyncPush::reply(run.pushAnswer);
  if (!answer) {
    return;
  }
  if (!*answer) {
    endRun(o_state, i_mirror, answer->error(), o_out);
    return;
  }
  // The server file is there: the server starts.
  HubBook::effect(o_out, io::Close{run.base + Hub::CHANNEL_PUSH});
  run.stage = RUN_STAGE_STARTING;
  HubBook::event(o_out, i_mirror,
                 PhaseChanged{run.request.ticket, MIRROR_STEP_STARTING});
  openStream(o_out, run.server, run.base + Hub::CHANNEL_SERVER,
             {adb::ServiceName::transport(run.request.serial),
              adb::ServiceName::shell(ServerArgs::mirror(
                  run.scid, run.request.displayId, run.request.maxSize))});
  HubBook::effect(o_out, io::StartTimer{run.base + Hub::TIMER_LIMIT,
                                        o_state.times.connectLimit});
}

void onServer(MirrorHubState& o_state, const uint32_t i_mirror,
              ports::IoEvent&& i_event, HubOuts& o_out) {
  HubRun& run = *runOf(o_state, i_mirror);
  if (std::holds_alternative<ports::Opened>(i_event)) {
    HubBook::send(o_out, run.base + Hub::CHANNEL_SERVER,
                  adb::StreamUpdate::opened(run.server).send);
    return;
  }
  if (auto* const closed = std::get_if<ports::Closed>(&i_event)) {
    adb::StreamUpdate::closed(run.server, std::move(closed->error));
    if (!run.serverOpen) {
      endRun(o_state, i_mirror,
             run.server.error.value_or(ioError("the server did not start")),
             o_out);
      return;
    }
    serverEnded(o_state, i_mirror, o_out);
    return;
  }
  auto* const received = std::get_if<ports::Received>(&i_event);
  if (received == nullptr) {
    return;
  }
  adb::StreamStep step =
      adb::StreamUpdate::received(run.server, received->bytes);
  HubBook::send(o_out, run.base + Hub::CHANNEL_SERVER, std::move(step.send));
  if (step.ended) {
    endRun(o_state, i_mirror,
           run.server.error.value_or(ioError("the server did not start")),
           o_out);
    return;
  }
  if (step.opened) {
    // The server runs: the app connects to its socket. The server accepts
    // the video channel first, and the control channel second.
    run.serverOpen = true;
    openSocket(o_out, run, Hub::CHANNEL_VIDEO);
  }
  run.log.add(step.data);
}

void onVideoChannel(MirrorHubState& o_state, const uint32_t i_mirror,
                    ports::IoEvent&& i_event, HubOuts& o_out) {
  HubRun& run = *runOf(o_state, i_mirror);
  if (std::holds_alternative<ports::Opened>(i_event)) {
    HubBook::send(o_out, run.base + Hub::CHANNEL_VIDEO,
                  adb::StreamUpdate::opened(run.video).send);
    return;
  }
  if (auto* const closed = std::get_if<ports::Closed>(&i_event)) {
    const bool wasOpen = adb::StreamUpdate::isOpen(run.video);
    adb::StreamUpdate::closed(run.video, std::move(closed->error));
    if (run.stage == RUN_STAGE_STARTING && !wasOpen) {
      closeSocket(run, Hub::CHANNEL_VIDEO, o_out);
      retryConnect(o_state, i_mirror, o_out);
    } else if (run.stage == RUN_STAGE_FLUSHING) {
      endRun(o_state, i_mirror, std::nullopt, o_out);
    } else if (run.video.error) {
      endRun(o_state, i_mirror, run.video.error, o_out);
    } else {
      waitLastWords(o_state, i_mirror,
                    run.started ? CONNECTION_ENDED : "the device sent no video",
                    o_out);
    }
    return;
  }
  auto* const received = std::get_if<ports::Received>(&i_event);
  if (received == nullptr) {
    return;
  }
  adb::StreamStep step =
      adb::StreamUpdate::received(run.video, received->bytes);
  HubBook::send(o_out, run.base + Hub::CHANNEL_VIDEO, std::move(step.send));
  if (step.ended) {
    closeSocket(run, Hub::CHANNEL_VIDEO, o_out);
    retryConnect(o_state, i_mirror, o_out);
    return;
  }
  if (step.opened) {
    // The server has read its file: the next mirror may start its own. The
    // video waits until the control channel is open too.
    run.stage = RUN_STAGE_CONTROL;
    run.lastTry.reset();
    HubBook::effect(o_out, io::PauseRead{run.base + Hub::CHANNEL_VIDEO});
    HubBook::effect(o_out, io::StartTimer{run.base + Hub::TIMER_LIMIT,
                                          o_state.times.connectLimit});
    openSocket(o_out, run, Hub::CHANNEL_CONTROL);
    run.early = std::move(step.data);
    releaseStart(o_state, i_mirror, o_out);
    return;
  }
  if (run.stage == RUN_STAGE_CONTROL) {
    run.early.insert(run.early.end(), step.data.begin(), step.data.end());
  } else if (run.stage == RUN_STAGE_RUNNING ||
             run.stage == RUN_STAGE_FLUSHING) {
    onVideo(o_state, i_mirror, step.data, o_out);
  }
}

void onControlChannel(MirrorHubState& o_state, const uint32_t i_mirror,
                      ports::IoEvent&& i_event, HubOuts& o_out) {
  HubRun& run = *runOf(o_state, i_mirror);
  if (std::holds_alternative<ports::Opened>(i_event)) {
    HubBook::send(o_out, run.base + Hub::CHANNEL_CONTROL,
                  adb::StreamUpdate::opened(run.control).send);
    return;
  }
  if (std::holds_alternative<ports::Sent>(i_event)) {
    run.controlQueued = 0U;
    HubBook::effect(o_out, io::CancelTimer{run.base + Hub::TIMER_WRITE});
    if (run.stage == RUN_STAGE_FLUSHING) {
      endRun(o_state, i_mirror, std::nullopt, o_out);
    }
    return;
  }
  if (auto* const closed = std::get_if<ports::Closed>(&i_event)) {
    adb::StreamUpdate::closed(run.control, std::move(closed->error));
    if (run.stage == RUN_STAGE_CONTROL) {
      closeSocket(run, Hub::CHANNEL_CONTROL, o_out);
      retryConnect(o_state, i_mirror, o_out);
    } else if (run.stage == RUN_STAGE_FLUSHING) {
      endRun(o_state, i_mirror, std::nullopt, o_out);
    } else {
      waitLastWords(o_state, i_mirror, CONNECTION_ENDED, o_out);
    }
    return;
  }
  auto* const received = std::get_if<ports::Received>(&i_event);
  if (received == nullptr) {
    return;
  }
  adb::StreamStep step =
      adb::StreamUpdate::received(run.control, received->bytes);
  HubBook::send(o_out, run.base + Hub::CHANNEL_CONTROL, std::move(step.send));
  if (step.ended) {
    closeSocket(run, Hub::CHANNEL_CONTROL, o_out);
    retryConnect(o_state, i_mirror, o_out);
    return;
  }
  if (step.opened) {
    run.stage = RUN_STAGE_RUNNING;
    HubBook::effect(o_out, io::CancelTimer{run.base + Hub::TIMER_LIMIT});
    HubBook::effect(o_out, io::ResumeRead{run.base + Hub::CHANNEL_VIDEO});
    const std::vector<std::byte> early = std::exchange(run.early, {});
    if (!early.empty()) {
      onVideo(o_state, i_mirror, early, o_out);
    }
  }
  // What the device sends back on the control channel is not used.
}

}  // namespace

void HubRunSteps::start(MirrorHubState& o_state, HubStart&& i_start,
                        HubOuts& o_out) {
  const auto found = o_state.mirrors.find(i_start.mirror);
  if (found == o_state.mirrors.end()) {
    return;
  }
  if (found->second.run) {
    endRun(o_state, i_start.mirror, std::nullopt, o_out);
  }
  HubMirror& mirror = o_state.mirrors.at(i_start.mirror);
  if (mirror.decoder == nullptr) {
    HubBook::event(o_out, i_start.mirror,
                   Stopped{i_start.request.ticket, ioError(NO_DECODER)});
    return;
  }
  HubRun run;
  run.base = HubBook::take(o_state, HubTag{i_start.mirror, HUB_PART_RUN, 0U});
  run.request = std::move(i_start.request);
  run.scid = i_start.scid;
  run.modified = i_start.modified;
  mirror.run = std::move(run);
  o_state.starts.push_back(i_start.mirror);
  if (o_state.starts.size() == 1U) {
    beginNextStart(o_state, o_out);
  }
}

void HubRunSteps::stop(MirrorHubState& o_state, const uint32_t i_mirror,
                       HubOuts& o_out) {
  HubRun* const run = runOf(o_state, i_mirror);
  if (run == nullptr || run->stage == RUN_STAGE_FLUSHING) {
    return;
  }
  if (run->stage == RUN_STAGE_RUNNING && run->controlQueued > 0U) {
    // The messages sent before the stop are written first. The timer of the
    // write runs.
    run->stage = RUN_STAGE_FLUSHING;
    return;
  }
  endRun(o_state, i_mirror, std::nullopt, o_out);
}

void HubRunSteps::control(MirrorHubState& o_state, const HubControl& i_control,
                          HubOuts& o_out) {
  HubRun* const run = runOf(o_state, i_control.mirror);
  if (run == nullptr || run->stage != RUN_STAGE_RUNNING ||
      run->controlQueued >= Hub::LARGEST_QUEUE) {
    return;
  }
  sendControl(o_state, *run, ControlCodec::encode(i_control.message), o_out);
}

void HubRunSteps::onChannel(MirrorHubState& o_state, const HubTag& i_tag,
                            const uint32_t i_number, ports::IoEvent&& i_event,
                            HubOuts& o_out) {
  const uint32_t mirror = i_tag.mirror;
  const HubRun* const run = runOf(o_state, mirror);
  if (run == nullptr) {
    return;
  }
  switch (i_number - run->base) {
    case Hub::CHANNEL_PUSH:
      onPush(o_state, mirror, std::move(i_event), o_out);
      return;
    case Hub::CHANNEL_SERVER:
      onServer(o_state, mirror, std::move(i_event), o_out);
      return;
    case Hub::CHANNEL_VIDEO:
      onVideoChannel(o_state, mirror, std::move(i_event), o_out);
      return;
    case Hub::CHANNEL_CONTROL:
      onControlChannel(o_state, mirror, std::move(i_event), o_out);
      return;
    default:
      return;
  }
}

void HubRunSteps::onTimer(MirrorHubState& o_state, const HubTag& i_tag,
                          const uint32_t i_number, HubOuts& o_out) {
  const uint32_t mirror = i_tag.mirror;
  HubRun* const run = runOf(o_state, mirror);
  if (run == nullptr) {
    return;
  }
  switch (i_number - run->base) {
    case Hub::TIMER_LIMIT:
      if (run->stage == RUN_STAGE_PUSHING) {
        failRun(o_state, mirror, NO_COPY_ANSWER, o_out);
      } else if (run->stage == RUN_STAGE_STARTING ||
                 run->stage == RUN_STAGE_CONTROL) {
        failRun(o_state, mirror,
                "the server did not start in time: " +
                    (run->lastTry ? run->lastTry->message
                                  : std::string("no answer")),
                o_out);
      }
      return;
    case Hub::TIMER_RETRY:
      if (run->stage == RUN_STAGE_STARTING) {
        openSocket(o_out, *run, Hub::CHANNEL_VIDEO);
      } else if (run->stage == RUN_STAGE_CONTROL) {
        openSocket(o_out, *run, Hub::CHANNEL_CONTROL);
      }
      return;
    case Hub::TIMER_GRACE:
      if (run->stage == RUN_STAGE_LAST_WORDS) {
        failWithReason(o_state, mirror, run->fallback, o_out);
      }
      return;
    case Hub::TIMER_WRITE:
      IV_LOG_WARNING("cannot write to the control channel of device {} in time",
                     run->request.serial);
      // In a stop, the user asked for the end: no error.
      endRun(o_state, mirror,
             run->stage == RUN_STAGE_FLUSHING
                 ? std::nullopt
                 : std::optional(
                       ioError("the device did not take the input in time")),
             o_out);
      return;
    default:
      return;
  }
}

void HubRunSteps::decoded(MirrorHubState& o_state, HubDecoded&& i_decoded,
                          HubOuts& o_out) {
  const auto found = o_state.mirrors.find(i_decoded.mirror);
  if (found == o_state.mirrors.end()) {
    return;  // the mirror left
  }
  HubMirror& mirror = found->second;
  mirror.decoderOut = false;
  if (mirror.resetDue) {
    mirror.resetDue = false;
    resetDecoder(o_state, i_decoded.mirror, o_out);
    return;
  }
  if (i_decoded.error && mirror.run && mirror.run->base == i_decoded.run) {
    endRun(o_state, i_decoded.mirror, std::move(i_decoded.error), o_out);
    return;
  }
  leaseDecoder(o_state, i_decoded.mirror, o_out);
}

void HubRunSteps::drop(MirrorHubState& o_state, const uint32_t i_mirror,
                       HubOuts& o_out) {
  HubMirror& mirror = o_state.mirrors.at(i_mirror);
  if (!mirror.run) {
    return;
  }
  closeRun(o_state, *mirror.run, o_out);
  const bool heldStart = holdsStart(mirror.run->stage);
  mirror.run.reset();
  if (heldStart) {
    releaseStart(o_state, i_mirror, o_out);
  }
}

}  // namespace iv::scrcpy
