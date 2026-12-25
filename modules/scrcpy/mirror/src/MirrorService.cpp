#include "iv/scrcpy/mirror/MirrorService.h"

#include <ctime>
#include <random>
#include <utility>
#include <vector>

#include "iv/base/Log.h"
#include "iv/mvu/Overloaded.h"

namespace iv::scrcpy {
namespace {

// The time of a copied file, in seconds since 1970.
uint32_t now() { return static_cast<uint32_t>(std::time(nullptr)); }

// Gives the bytes that wait in the stream to the hub, if there are any. When
// there are none, the stream calls toSend again at its next bytes.
void sendWaiting(MirrorHub& o_hub, const uint32_t i_mirror,
                 const uint32_t i_stream, MirrorStream& o_stream) {
  std::string bytes;
  const std::optional<bool> ends = o_stream.takeToSend(bytes);
  if (ends && (!bytes.empty() || *ends)) {
    o_hub.post(HubStreamWrite{i_mirror, i_stream, std::move(bytes), *ends});
  }
}

}  // namespace

MirrorService::MirrorService(MirrorHub& o_hub,
                             ports::VideoSink* const i_decoder,
                             std::function<void()> i_wake)
    : m_hub(o_hub), m_wake(std::move(i_wake)) {
  m_mirror = m_hub.join(*this, i_decoder);
}

MirrorService::~MirrorService() {
  m_hub.leave(m_mirror);  // no news comes after this
  std::map<uint32_t, std::shared_ptr<MirrorStream>> streams;
  std::map<uint32_t, std::shared_ptr<MirrorPush>> copies;
  {
    const std::lock_guard lock(m_mutex);
    streams = std::move(m_streams);
    copies = std::move(m_copies);
  }
  for (const auto& [number, stream] : streams) {
    stream->setHooks({});
    stream->end(STREAM_FAULT_NO_DEVICE);
  }
  for (const auto& [number, copy] : copies) {
    copy->end(PUSH_STATUS_NO_DEVICE);
  }
}

void MirrorService::start(const MirrorRequest& i_request) {
  IV_LOG_INFO("starting the mirror of device {}, display {}", i_request.serial,
              i_request.displayId);
  // A scid keeps the sockets of two mirrors on one device apart. 31 bits, as
  // scrcpy has it.
  std::random_device random;
  m_hub.post(HubStart{m_mirror, i_request, random() & 0x7FFFFFFFU, now()});
}

void MirrorService::stop() {
  IV_LOG_INFO("stopping the mirror");
  m_hub.post(HubStop{m_mirror});
}

void MirrorService::send(ControlMessage i_message) {
  m_hub.post(HubControl{m_mirror, std::move(i_message)});
}

void MirrorService::listDisplays(const std::string& i_serial,
                                 const uint64_t i_ticket) {
  m_hub.post(HubListDisplays{m_mirror, i_serial, i_ticket});
}

void MirrorService::shell(const std::string& i_serial,
                          const std::string& i_command) {
  m_hub.post(HubShell{m_mirror, i_serial, i_command, false, 0U, {}});
}

void MirrorService::exec(const std::string& i_serial,
                         const std::string& i_command, const uint64_t i_ticket,
                         const std::chrono::milliseconds i_time) {
  m_hub.post(HubShell{m_mirror, i_serial, i_command, true, i_ticket, i_time});
}

void MirrorService::openStream(const std::string& i_serial,
                               std::shared_ptr<MirrorStream> i_stream,
                               const StreamTarget& i_target) {
  uint32_t number = 0U;
  std::vector<std::shared_ptr<MirrorStream>> closed;
  {
    const std::lock_guard lock(m_mutex);
    // A stream that the app closed got no news of its end.
    std::erase_if(m_streams, [&closed](const auto& i_entry) {
      if (i_entry.second->state() != STREAM_STATE_ENDED) {
        return false;
      }
      closed.push_back(i_entry.second);
      return true;
    });
    number = m_nextStream++;
    m_streams[number] = i_stream;
  }
  for (const auto& stream : closed) {
    stream->setHooks({});  // the app may keep it longer than the hub lives
  }
  m_hub.post(HubOpenStream{m_mirror, number, i_serial, i_target});
  // After the open: bytes that wait go with the first hook. The hooks hold the
  // hub, not this object, and the stream calls them itself.
  MirrorHub* const hub = &m_hub;
  const uint32_t mirror = m_mirror;
  MirrorStream* const stream = i_stream.get();
  i_stream->setHooks(
      {.wake = m_wake,
       .cancel = [hub, mirror,
                  number] { hub->post(HubStreamClose{mirror, number}); },
       .toSend = [hub, mirror, number,
                  stream] { sendWaiting(*hub, mirror, number, *stream); },
       .fill =
           [hub, mirror, number](const bool i_full) {
             hub->post(HubStreamFill{mirror, number, i_full});
           }});
}

void MirrorService::push(const std::string& i_serial,
                         std::shared_ptr<MirrorPush> i_push,
                         std::shared_ptr<const base::ByteSource> i_data,
                         const std::string& i_path, const uint32_t i_mode) {
  uint32_t number = 0U;
  {
    const std::lock_guard lock(m_mutex);
    number = m_nextCopy++;
    m_copies[number] = std::move(i_push);
  }
  m_hub.post(HubPush{m_mirror, number, i_serial, std::move(i_data), i_path,
                     i_mode, now()});
}

void MirrorService::endDeviceWork() {
  std::map<uint32_t, std::shared_ptr<MirrorStream>> streams;
  std::map<uint32_t, std::shared_ptr<MirrorPush>> copies;
  {
    const std::lock_guard lock(m_mutex);
    streams = std::exchange(m_streams, {});
    copies = std::exchange(m_copies, {});
  }
  for (const auto& [number, stream] : streams) {
    stream->end(STREAM_FAULT_NO_DEVICE);
    stream->setHooks({});  // the app may keep it longer than the hub lives
  }
  for (const auto& [number, copy] : copies) {
    copy->end(PUSH_STATUS_NO_DEVICE);
  }
  m_hub.post(HubEndDeviceWork{m_mirror});
}

std::vector<MirrorEvent> MirrorService::drain() {
  const std::lock_guard lock(m_mutex);
  return std::exchange(m_events, {});
}

std::shared_ptr<MirrorStream> MirrorService::streamOf(const uint32_t i_stream) {
  const std::lock_guard lock(m_mutex);
  const auto found = m_streams.find(i_stream);
  return found == m_streams.end() ? nullptr : found->second;
}

void MirrorService::take(MirrorHubNews& i_news) {
  std::visit(mvu::Overloaded{
                 [this](HubEvent& i_event) {
                   {
                     const std::lock_guard lock(m_mutex);
                     m_events.push_back(std::move(i_event.event));
                   }
                   m_wake();
                 },
                 [this](const HubStreamOpened& i_opened) {
                   if (const auto stream = streamOf(i_opened.stream)) {
                     stream->opened(i_opened.separate);
                   }
                 },
                 [this](const HubStreamOutput& i_output) {
                   if (const auto stream = streamOf(i_output.stream)) {
                     static_cast<void>(
                         stream->append(i_output.output, i_output.bytes));
                   }
                 },
                 [this](const HubStreamExited& i_exited) {
                   if (const auto stream = streamOf(i_exited.stream)) {
                     stream->exited(i_exited.code);
                   }
                 },
                 [this](HubStreamEnded& i_ended) {
                   std::shared_ptr<MirrorStream> stream;
                   {
                     const std::lock_guard lock(m_mutex);
                     const auto found = m_streams.find(i_ended.stream);
                     if (found == m_streams.end()) {
                       return;
                     }
                     stream = std::move(found->second);
                     m_streams.erase(found);
                   }
                   stream->end(i_ended.fault, std::move(i_ended.message));
                   // The app may keep it longer than the hub lives.
                   stream->setHooks({});
                 },
                 [this](const HubStreamSent& i_sent) {
                   if (const auto stream = streamOf(i_sent.stream)) {
                     sendWaiting(m_hub, m_mirror, i_sent.stream, *stream);
                   }
                 },
                 [this](HubCopyEnded& i_ended) {
                   std::shared_ptr<MirrorPush> copy;
                   {
                     const std::lock_guard lock(m_mutex);
                     const auto found = m_copies.find(i_ended.copy);
                     if (found == m_copies.end()) {
                       return;
                     }
                     copy = std::move(found->second);
                     m_copies.erase(found);
                   }
                   if (copy->end(i_ended.status, std::move(i_ended.message))) {
                     m_wake();
                   }
                 },
             },
             i_news);
}

}  // namespace iv::scrcpy
