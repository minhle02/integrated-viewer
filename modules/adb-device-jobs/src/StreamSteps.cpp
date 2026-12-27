#include "StreamSteps.h"

#include <algorithm>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

#include "iv/adb/FeatureList.h"
#include "iv/adb/ServiceName.h"
#include "iv/base/Log.h"

namespace iv::adbdevicejobs {
namespace {

using Hub = AdbDeviceJobsUpdate;

// The stream of the tag's client and item, or null.
StreamWork* streamOf(AdbDeviceJobsState& o_state, const JobTag& i_tag) {
  const auto client = o_state.clients.find(i_tag.client);
  if (client == o_state.clients.end()) {
    return nullptr;
  }
  const auto found = client->second.streams.find(i_tag.item);
  return found == client->second.streams.end() ? nullptr : &found->second;
}

void openChannel(JobOuts& o_out, StreamWork& o_stream,
                 std::vector<std::string> i_services) {
  o_stream.stream = adb::StreamUpdate::start(std::move(i_services));
  JobBook::effect(o_out, io::Open{o_stream.base, ports::AdbServer{}});
}

// The service of the stream itself, once the features are known.
void openTarget(JobOuts& o_out, StreamWork& o_stream) {
  o_stream.stage = STREAM_STAGE_OPENING;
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

void endStream(AdbDeviceJobsState& o_state, const uint32_t i_client,
               const uint32_t i_stream, const StreamFault i_fault,
               std::string i_message, JobOuts& o_out) {
  JobClient& client = o_state.clients.at(i_client);
  const StreamWork& stream = client.streams.at(i_stream);
  if (i_fault == STREAM_FAULT_FAILED) {
    IV_LOG_WARNING("a stream to the device failed: {}", i_message);
  }
  JobBook::endWork(o_out, stream.base);
  JobBook::give(o_state, stream.base);
  client.streams.erase(i_stream);
  JobBook::tell(o_out, JobsStreamEnded{i_client, i_stream, i_fault,
                                       std::move(i_message)});
}

void failStream(AdbDeviceJobsState& o_state, const uint32_t i_client,
                const uint32_t i_item, const StreamWork& i_stream,
                JobOuts& o_out) {
  endStream(o_state, i_client, i_item, STREAM_FAULT_FAILED,
            i_stream.stream.error ? i_stream.stream.error->message
                                  : std::string("the stream did not open"),
            o_out);
}

// Writes what the app gave. With shell protocol 2, the bytes go in packets,
// and the end of the input is a packet too. A plain stream cannot say that
// its input ended.
void sendInput(JobOuts& o_out, const uint32_t i_client, const uint32_t i_item,
               StreamWork& o_stream, const std::chrono::milliseconds i_limit) {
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
    JobBook::tell(o_out, JobsStreamSent{i_client, i_item});
    return;
  }
  o_stream.writing = true;
  JobBook::send(o_out, o_stream.base, std::move(bytes));
  JobBook::effect(o_out, io::StartTimer{o_stream.base + 1U, i_limit});
}

// The data of a stream that is open.
void onData(AdbDeviceJobsState& o_state, const uint32_t i_client,
            const uint32_t i_item, std::vector<std::byte> i_data,
            JobOuts& o_out) {
  StreamWork& stream =
      *streamOf(o_state, JobTag{i_client, JOB_PART_STREAM, i_item});
  if (!stream.separate) {
    if (!i_data.empty()) {
      JobBook::tell(o_out,
                    JobsStreamOutput{i_client, i_item, STREAM_OUTPUT_STDOUT,
                                     std::move(i_data)});
    }
    return;
  }
  stream.packets.feed(i_data);
  while (auto packet = stream.packets.next()) {
    switch (packet->id) {
      case adb::SHELL_PACKET_ID_STDOUT:
      case adb::SHELL_PACKET_ID_STDERR:
        JobBook::tell(o_out,
                      JobsStreamOutput{i_client, i_item,
                                       packet->id == adb::SHELL_PACKET_ID_STDERR
                                           ? STREAM_OUTPUT_STDERR
                                           : STREAM_OUTPUT_STDOUT,
                                       std::move(packet->data)});
        break;
      case adb::SHELL_PACKET_ID_EXIT:
        JobBook::tell(o_out, JobsStreamExited{
                                 i_client, i_item,
                                 packet->data.empty()
                                     ? 0
                                     : static_cast<int32_t>(packet->data[0])});
        endStream(o_state, i_client, i_item, STREAM_FAULT_NONE, {}, o_out);
        return;
      default:
        break;
    }
  }
}

}  // namespace

void StreamSteps::open(AdbDeviceJobsState& o_state, JobsOpenStream&& i_open,
                       JobOuts& o_out) {
  const auto found = o_state.clients.find(i_open.client);
  if (found == o_state.clients.end() ||
      found->second.streams.contains(i_open.stream)) {
    return;
  }
  StreamWork stream;
  stream.base = JobBook::take(
      o_state, JobTag{i_open.client, JOB_PART_STREAM, i_open.stream});
  stream.serial = std::move(i_open.serial);
  stream.target = std::move(i_open.target);
  if (stream.target.kind == STREAM_KIND_PROCESS) {
    stream.stage = STREAM_STAGE_FEATURES;
    openChannel(o_out, stream, {adb::ServiceName::features(stream.serial)});
  } else {
    openTarget(o_out, stream);
  }
  JobBook::effect(o_out, io::StartTimer{stream.base + 1U, o_state.times.reply});
  o_state.clients.at(i_open.client)
      .streams.emplace(i_open.stream, std::move(stream));
}

void StreamSteps::write(AdbDeviceJobsState& o_state, JobsStreamWrite&& i_write,
                        JobOuts& o_out) {
  StreamWork* const stream = streamOf(
      o_state, JobTag{i_write.client, JOB_PART_STREAM, i_write.stream});
  if (stream == nullptr) {
    return;
  }
  stream->input += i_write.bytes;
  stream->inputEnds = stream->inputEnds || i_write.inputEnds;
  if (stream->stage == STREAM_STAGE_OPEN && !stream->writing) {
    sendInput(o_out, i_write.client, i_write.stream, *stream,
              o_state.times.streamWrite);
  }
}

void StreamSteps::fill(AdbDeviceJobsState& o_state,
                       const JobsStreamFill& i_fill, JobOuts& o_out) {
  const StreamWork* const stream =
      streamOf(o_state, JobTag{i_fill.client, JOB_PART_STREAM, i_fill.stream});
  if (stream == nullptr) {
    return;
  }
  if (i_fill.full) {
    JobBook::effect(o_out, io::PauseRead{stream->base});
  } else {
    JobBook::effect(o_out, io::ResumeRead{stream->base});
  }
}

void StreamSteps::close(AdbDeviceJobsState& o_state,
                        const JobsStreamClose& i_close, JobOuts& o_out) {
  const StreamWork* const stream = streamOf(
      o_state, JobTag{i_close.client, JOB_PART_STREAM, i_close.stream});
  if (stream == nullptr) {
    return;
  }
  JobBook::endWork(o_out, stream->base);
  JobBook::give(o_state, stream->base);
  o_state.clients.at(i_close.client).streams.erase(i_close.stream);
}

void StreamSteps::onStream(AdbDeviceJobsState& o_state, const uint32_t i_client,
                           const uint32_t i_stream, ports::IoEvent&& i_event,
                           JobOuts& o_out) {
  StreamWork* const stream =
      streamOf(o_state, JobTag{i_client, JOB_PART_STREAM, i_stream});
  if (stream == nullptr) {
    return;
  }
  if (std::holds_alternative<ports::Opened>(i_event)) {
    JobBook::send(o_out, stream->base,
                  adb::StreamUpdate::opened(stream->stream).send);
    return;
  }
  if (std::holds_alternative<ports::Sent>(i_event)) {
    if (!stream->writing) {
      return;
    }
    stream->writing = false;
    JobBook::effect(o_out, io::CancelTimer{stream->base + 1U});
    if (!stream->input.empty() || stream->inputEnds) {
      sendInput(o_out, i_client, i_stream, *stream, o_state.times.streamWrite);
    } else {
      JobBook::tell(o_out, JobsStreamSent{i_client, i_stream});
    }
    return;
  }
  if (auto* const closed = std::get_if<ports::Closed>(&i_event)) {
    const bool wasOpen = stream->stage == STREAM_STAGE_OPEN;
    adb::StreamUpdate::closed(stream->stream, std::move(closed->error));
    if (!wasOpen || stream->stream.error) {
      failStream(o_state, i_client, i_stream, *stream, o_out);
    } else {
      endStream(o_state, i_client, i_stream, STREAM_FAULT_NONE, {}, o_out);
    }
    return;
  }
  auto* const received = std::get_if<ports::Received>(&i_event);
  if (received == nullptr) {
    return;
  }
  adb::StreamStep step =
      adb::StreamUpdate::received(stream->stream, received->bytes);
  JobBook::send(o_out, stream->base, std::move(step.send));
  if (step.ended) {
    failStream(o_state, i_client, i_stream, *stream, o_out);
    return;
  }
  if (stream->stage == STREAM_STAGE_FEATURES) {
    JobBook::append(stream->features, step.data);
    const auto features = adb::FeatureList::parse(stream->features);
    if (!features) {
      return;
    }
    stream->separate =
        std::ranges::find(*features, adb::FeatureList::SHELL_V2) !=
        features->end();
    JobBook::effect(o_out, io::Close{stream->base});
    openTarget(o_out, *stream);
    return;
  }
  if (step.opened) {
    stream->stage = STREAM_STAGE_OPEN;
    JobBook::effect(o_out, io::CancelTimer{stream->base + 1U});
    JobBook::tell(o_out,
                  JobsStreamOpened{i_client, i_stream, stream->separate});
    if (!stream->input.empty() || stream->inputEnds) {
      sendInput(o_out, i_client, i_stream, *stream, o_state.times.streamWrite);
    }
  }
  if (stream->stage == STREAM_STAGE_OPEN) {
    onData(o_state, i_client, i_stream, std::move(step.data), o_out);
  }
}

void StreamSteps::timedOut(AdbDeviceJobsState& o_state, const uint32_t i_client,
                           const uint32_t i_stream, JobOuts& o_out) {
  const StreamWork* const stream =
      streamOf(o_state, JobTag{i_client, JOB_PART_STREAM, i_stream});
  if (stream == nullptr) {
    return;
  }
  endStream(o_state, i_client, i_stream, STREAM_FAULT_FAILED,
            stream->stage == STREAM_STAGE_OPEN
                ? "the device did not take the bytes in time"
                : "the adb server did not answer",
            o_out);
}

void StreamSteps::drop(AdbDeviceJobsState& o_state, const uint32_t i_client,
                       JobOuts& o_out) {
  JobClient& client = o_state.clients.at(i_client);
  for (const auto& [number, stream] : client.streams) {
    JobBook::endWork(o_out, stream.base);
    JobBook::give(o_state, stream.base);
  }
  client.streams.clear();
}

}  // namespace iv::adbdevicejobs
