#include "HubStreamSteps.h"

#include <algorithm>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/adb/FeatureList.h"
#include "iv/adb/ServiceName.h"
#include "iv/base/Log.h"

namespace iv::scrcpy {
namespace {

using Hub = MirrorHubUpdate;

// The stream of the tag's mirror and item, or null.
HubStream* streamOf(MirrorHubState& o_state, const HubTag& i_tag) {
  const auto mirror = o_state.mirrors.find(i_tag.mirror);
  if (mirror == o_state.mirrors.end()) {
    return nullptr;
  }
  const auto found = mirror->second.streams.find(i_tag.item);
  return found == mirror->second.streams.end() ? nullptr : &found->second;
}

void openChannel(HubOuts& o_out, HubStream& o_stream,
                 std::vector<std::string> i_services) {
  o_stream.stream = adb::StreamUpdate::start(std::move(i_services));
  HubBook::effect(o_out, io::Open{o_stream.base, ports::AdbServer{}});
}

// The service of the stream itself, once the features are known.
void openTarget(HubOuts& o_out, HubStream& o_stream) {
  o_stream.stage = HUB_STREAM_STAGE_OPENING;
  const std::string transport = adb::ServiceName::transport(o_stream.serial);
  switch (o_stream.target.kind) {
    case STREAM_KIND_PROCESS:
      openChannel(
          o_out, o_stream,
          {transport, o_stream.separate
                          ? adb::ServiceName::shellRaw(o_stream.target.text)
                          : adb::ServiceName::shell(o_stream.target.text)});
      return;
    case STREAM_KIND_TCP:
      openChannel(o_out, o_stream,
                  {transport, adb::ServiceName::tcp(o_stream.target.port)});
      return;
    default:
      openChannel(
          o_out, o_stream,
          {transport, adb::ServiceName::localAbstract(o_stream.target.text)});
      return;
  }
}

void endStream(MirrorHubState& o_state, const uint32_t i_mirror,
               const uint32_t i_stream, const StreamFault i_fault,
               std::string i_message, HubOuts& o_out) {
  HubMirror& mirror = o_state.mirrors.at(i_mirror);
  const HubStream& stream = mirror.streams.at(i_stream);
  if (i_fault == STREAM_FAULT_FAILED) {
    IV_LOG_WARNING("a plugin's stream failed: {}", i_message);
  }
  HubBook::endWork(o_out, stream.base);
  HubBook::give(o_state, HUB_PART_STREAM, stream.base);
  mirror.streams.erase(i_stream);
  HubBook::tell(
      o_out, HubStreamEnded{i_mirror, i_stream, i_fault, std::move(i_message)});
}

void failStream(MirrorHubState& o_state, const uint32_t i_mirror,
                const uint32_t i_item, const HubStream& i_stream,
                HubOuts& o_out) {
  endStream(o_state, i_mirror, i_item, STREAM_FAULT_FAILED,
            i_stream.stream.error ? i_stream.stream.error->message
                                  : std::string("the stream did not open"),
            o_out);
}

// Writes what the app gave. With shell protocol 2, the bytes go in packets,
// and the end of the input is a packet too. A plain stream cannot say that
// its input ended.
void sendInput(HubOuts& o_out, const uint32_t i_mirror, const uint32_t i_item,
               HubStream& o_stream, const std::chrono::milliseconds i_limit) {
  std::vector<std::byte> bytes;
  const std::span<const std::byte> input =
      std::as_bytes(std::span(o_stream.input));
  if (o_stream.separate) {
    if (!input.empty()) {
      bytes = adb::ShellPacket::encode(adb::SHELL_PACKET_ID_STDIN, input);
    }
    if (o_stream.inputEnds) {
      const auto end =
          adb::ShellPacket::encode(adb::SHELL_PACKET_ID_CLOSE_STDIN, {});
      bytes.insert(bytes.end(), end.begin(), end.end());
    }
  } else {
    bytes.assign(input.begin(), input.end());
  }
  o_stream.input.clear();
  o_stream.inputEnds = false;
  if (bytes.empty()) {
    HubBook::tell(o_out, HubStreamSent{i_mirror, i_item});
    return;
  }
  o_stream.writing = true;
  HubBook::send(o_out, o_stream.base, std::move(bytes));
  HubBook::effect(o_out, io::StartTimer{o_stream.base + 1U, i_limit});
}

// The data of a stream that is open.
void onData(MirrorHubState& o_state, const uint32_t i_mirror,
            const uint32_t i_item, std::vector<std::byte> i_data,
            HubOuts& o_out) {
  HubStream& stream =
      *streamOf(o_state, HubTag{i_mirror, HUB_PART_STREAM, i_item});
  if (!stream.separate) {
    if (!i_data.empty()) {
      HubBook::tell(o_out,
                    HubStreamOutput{i_mirror, i_item, STREAM_OUTPUT_STDOUT,
                                    std::move(i_data)});
    }
    return;
  }
  stream.packets.feed(i_data);
  while (auto packet = stream.packets.next()) {
    switch (packet->id) {
      case adb::SHELL_PACKET_ID_STDOUT:
      case adb::SHELL_PACKET_ID_STDERR:
        HubBook::tell(o_out,
                      HubStreamOutput{i_mirror, i_item,
                                      packet->id == adb::SHELL_PACKET_ID_STDERR
                                          ? STREAM_OUTPUT_STDERR
                                          : STREAM_OUTPUT_STDOUT,
                                      std::move(packet->data)});
        break;
      case adb::SHELL_PACKET_ID_EXIT:
        HubBook::tell(o_out, HubStreamExited{
                                 i_mirror, i_item,
                                 packet->data.empty()
                                     ? 0
                                     : static_cast<int32_t>(packet->data[0])});
        endStream(o_state, i_mirror, i_item, STREAM_FAULT_NONE, {}, o_out);
        return;
      default:
        break;
    }
  }
}

}  // namespace

void HubStreamSteps::open(MirrorHubState& o_state, HubOpenStream&& i_open,
                          HubOuts& o_out) {
  const auto found = o_state.mirrors.find(i_open.mirror);
  if (found == o_state.mirrors.end() ||
      found->second.streams.contains(i_open.stream)) {
    return;
  }
  HubStream stream;
  stream.base = HubBook::take(
      o_state, HubTag{i_open.mirror, HUB_PART_STREAM, i_open.stream});
  stream.serial = std::move(i_open.serial);
  stream.target = std::move(i_open.target);
  if (stream.target.kind == STREAM_KIND_PROCESS) {
    stream.stage = HUB_STREAM_STAGE_FEATURES;
    openChannel(o_out, stream, {adb::ServiceName::features(stream.serial)});
  } else {
    openTarget(o_out, stream);
  }
  HubBook::effect(o_out, io::StartTimer{stream.base + 1U, o_state.times.reply});
  o_state.mirrors.at(i_open.mirror)
      .streams.emplace(i_open.stream, std::move(stream));
}

void HubStreamSteps::write(MirrorHubState& o_state, HubStreamWrite&& i_write,
                           HubOuts& o_out) {
  HubStream* const stream = streamOf(
      o_state, HubTag{i_write.mirror, HUB_PART_STREAM, i_write.stream});
  if (stream == nullptr) {
    return;
  }
  stream->input += i_write.bytes;
  stream->inputEnds = stream->inputEnds || i_write.inputEnds;
  if (stream->stage == HUB_STREAM_STAGE_OPEN && !stream->writing) {
    sendInput(o_out, i_write.mirror, i_write.stream, *stream,
              o_state.times.streamWrite);
  }
}

void HubStreamSteps::fill(MirrorHubState& o_state, const HubStreamFill& i_fill,
                          HubOuts& o_out) {
  const HubStream* const stream =
      streamOf(o_state, HubTag{i_fill.mirror, HUB_PART_STREAM, i_fill.stream});
  if (stream == nullptr) {
    return;
  }
  if (i_fill.full) {
    HubBook::effect(o_out, io::PauseRead{stream->base});
  } else {
    HubBook::effect(o_out, io::ResumeRead{stream->base});
  }
}

void HubStreamSteps::close(MirrorHubState& o_state,
                           const HubStreamClose& i_close, HubOuts& o_out) {
  const HubStream* const stream = streamOf(
      o_state, HubTag{i_close.mirror, HUB_PART_STREAM, i_close.stream});
  if (stream == nullptr) {
    return;
  }
  HubBook::endWork(o_out, stream->base);
  HubBook::give(o_state, HUB_PART_STREAM, stream->base);
  o_state.mirrors.at(i_close.mirror).streams.erase(i_close.stream);
}

void HubStreamSteps::onStream(MirrorHubState& o_state, const uint32_t i_mirror,
                              const uint32_t i_stream, ports::IoEvent&& i_event,
                              HubOuts& o_out) {
  HubStream* const stream =
      streamOf(o_state, HubTag{i_mirror, HUB_PART_STREAM, i_stream});
  if (stream == nullptr) {
    return;
  }
  if (std::holds_alternative<ports::Opened>(i_event)) {
    HubBook::send(o_out, stream->base,
                  adb::StreamUpdate::opened(stream->stream).send);
    return;
  }
  if (std::holds_alternative<ports::Sent>(i_event)) {
    if (!stream->writing) {
      return;
    }
    stream->writing = false;
    HubBook::effect(o_out, io::CancelTimer{stream->base + 1U});
    if (!stream->input.empty() || stream->inputEnds) {
      sendInput(o_out, i_mirror, i_stream, *stream, o_state.times.streamWrite);
    } else {
      HubBook::tell(o_out, HubStreamSent{i_mirror, i_stream});
    }
    return;
  }
  if (auto* const closed = std::get_if<ports::Closed>(&i_event)) {
    const bool wasOpen = stream->stage == HUB_STREAM_STAGE_OPEN;
    adb::StreamUpdate::closed(stream->stream, std::move(closed->error));
    if (!wasOpen || stream->stream.error) {
      failStream(o_state, i_mirror, i_stream, *stream, o_out);
    } else {
      endStream(o_state, i_mirror, i_stream, STREAM_FAULT_NONE, {}, o_out);
    }
    return;
  }
  auto* const received = std::get_if<ports::Received>(&i_event);
  if (received == nullptr) {
    return;
  }
  adb::StreamStep step =
      adb::StreamUpdate::received(stream->stream, received->bytes);
  HubBook::send(o_out, stream->base, std::move(step.send));
  if (step.ended) {
    failStream(o_state, i_mirror, i_stream, *stream, o_out);
    return;
  }
  if (stream->stage == HUB_STREAM_STAGE_FEATURES) {
    HubBook::append(stream->features, step.data);
    const auto features = adb::FeatureList::parse(stream->features);
    if (!features) {
      return;
    }
    stream->separate =
        std::ranges::find(*features, adb::FeatureList::SHELL_V2) !=
        features->end();
    HubBook::effect(o_out, io::Close{stream->base});
    openTarget(o_out, *stream);
    return;
  }
  if (step.opened) {
    stream->stage = HUB_STREAM_STAGE_OPEN;
    HubBook::effect(o_out, io::CancelTimer{stream->base + 1U});
    HubBook::tell(o_out, HubStreamOpened{i_mirror, i_stream, stream->separate});
    if (!stream->input.empty() || stream->inputEnds) {
      sendInput(o_out, i_mirror, i_stream, *stream, o_state.times.streamWrite);
    }
  }
  if (stream->stage == HUB_STREAM_STAGE_OPEN) {
    onData(o_state, i_mirror, i_stream, std::move(step.data), o_out);
  }
}

void HubStreamSteps::timedOut(MirrorHubState& o_state, const uint32_t i_mirror,
                              const uint32_t i_stream, HubOuts& o_out) {
  const HubStream* const stream =
      streamOf(o_state, HubTag{i_mirror, HUB_PART_STREAM, i_stream});
  if (stream == nullptr) {
    return;
  }
  endStream(o_state, i_mirror, i_stream, STREAM_FAULT_FAILED,
            stream->stage == HUB_STREAM_STAGE_OPEN
                ? "the device did not take the bytes in time"
                : "the adb server did not answer",
            o_out);
}

void HubStreamSteps::drop(MirrorHubState& o_state, const uint32_t i_mirror,
                          HubOuts& o_out) {
  HubMirror& mirror = o_state.mirrors.at(i_mirror);
  for (const auto& [number, stream] : mirror.streams) {
    HubBook::endWork(o_out, stream.base);
    HubBook::give(o_state, HUB_PART_STREAM, stream.base);
  }
  mirror.streams.clear();
}

}  // namespace iv::scrcpy
