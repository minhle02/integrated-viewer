#include "iv/adbdevicejobs/AdbDeviceJobsClient.h"

#include <ctime>
#include <optional>
#include <utility>
#include <variant>
#include <vector>

#include "iv/mvu/Overloaded.h"

namespace iv::adbdevicejobs {
namespace {

// The time of a copied file, in seconds since 1970.
uint32_t now() { return static_cast<uint32_t>(std::time(nullptr)); }

// Gives the bytes that wait in the stream to the hub, if there are any. When
// there are none, the stream calls toSend again at its next bytes.
void sendWaiting(AdbDeviceJobsHub& o_hub, const uint32_t i_client,
                 const uint32_t i_stream, JobStream& o_stream) {
  std::string bytes;
  const std::optional<bool> ends = o_stream.takeToSend(bytes);
  if (ends && (!bytes.empty() || *ends)) {
    o_hub.post(JobsStreamWrite{i_client, i_stream, std::move(bytes), *ends});
  }
}

}  // namespace

AdbDeviceJobsClient::AdbDeviceJobsClient(AdbDeviceJobsHub& o_hub,
                                         std::function<void()> i_wake)
    : m_hub(o_hub), m_wake(std::move(i_wake)) {
  m_client = m_hub.join(*this);
}

AdbDeviceJobsClient::~AdbDeviceJobsClient() {
  m_hub.leave(m_client);  // no news comes after this
  std::map<uint32_t, std::shared_ptr<JobStream>> streams;
  std::map<uint32_t, std::shared_ptr<JobPush>> copies;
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

void AdbDeviceJobsClient::shell(const std::string& i_serial,
                                const std::string& i_command) {
  m_hub.post(JobsShell{m_client, i_serial, i_command, false, 0U, {}});
}

void AdbDeviceJobsClient::exec(const std::string& i_serial,
                               const std::string& i_command,
                               const uint64_t i_ticket,
                               const std::chrono::milliseconds i_time) {
  m_hub.post(JobsShell{m_client, i_serial, i_command, true, i_ticket, i_time});
}

void AdbDeviceJobsClient::openStream(const std::string& i_serial,
                                     const std::shared_ptr<JobStream>& i_stream,
                                     const StreamTarget& i_target) {
  uint32_t number = 0U;
  std::vector<std::shared_ptr<JobStream>> closed;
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
  m_hub.post(JobsOpenStream{m_client, number, i_serial, i_target});
  // After the open: bytes that wait go with the first hook. The hooks hold the
  // hub, not this object, and the stream calls them itself.
  AdbDeviceJobsHub* const hub = &m_hub;
  const uint32_t client = m_client;
  JobStream* const stream = i_stream.get();
  i_stream->setHooks(
      {.wake = m_wake,
       .cancel = [hub, client,
                  number] { hub->post(JobsStreamClose{client, number}); },
       .toSend = [hub, client, number,
                  stream] { sendWaiting(*hub, client, number, *stream); },
       .fill =
           [hub, client, number](const bool i_full) {
             hub->post(JobsStreamFill{client, number, i_full});
           }});
}

void AdbDeviceJobsClient::push(const std::string& i_serial,
                               std::shared_ptr<JobPush> i_push,
                               std::shared_ptr<const base::ByteSource> i_data,
                               const std::string& i_path,
                               const uint32_t i_mode) {
  uint32_t number = 0U;
  {
    const std::lock_guard lock(m_mutex);
    number = m_nextCopy++;
    m_copies[number] = std::move(i_push);
  }
  m_hub.post(JobsPush{m_client, number, i_serial, std::move(i_data), i_path,
                      i_mode, now()});
}

void AdbDeviceJobsClient::endAll() {
  std::map<uint32_t, std::shared_ptr<JobStream>> streams;
  std::map<uint32_t, std::shared_ptr<JobPush>> copies;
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
  m_hub.post(JobsEndClient{m_client});
}

std::vector<ShellDone> AdbDeviceJobsClient::takeShellDone() {
  const std::lock_guard lock(m_mutex);
  return std::exchange(m_done, {});
}

std::shared_ptr<JobStream> AdbDeviceJobsClient::streamOf(
    const uint32_t i_stream) {
  const std::lock_guard lock(m_mutex);
  const auto found = m_streams.find(i_stream);
  return found == m_streams.end() ? nullptr : found->second;
}

void AdbDeviceJobsClient::take(AdbDeviceJobsNews& i_news) {
  std::visit(mvu::Overloaded{
                 [this](JobsShellDone& i_done) {
                   {
                     const std::lock_guard lock(m_mutex);
                     m_done.push_back(std::move(i_done.done));
                   }
                   m_wake();
                 },
                 [this](const JobsStreamOpened& i_opened) {
                   if (const auto stream = streamOf(i_opened.stream)) {
                     stream->opened(i_opened.separate);
                   }
                 },
                 [this](const JobsStreamOutput& i_output) {
                   if (const auto stream = streamOf(i_output.stream)) {
                     static_cast<void>(
                         stream->append(i_output.output, i_output.bytes));
                   }
                 },
                 [this](const JobsStreamExited& i_exited) {
                   if (const auto stream = streamOf(i_exited.stream)) {
                     stream->exited(i_exited.code);
                   }
                 },
                 [this](JobsStreamEnded& i_ended) {
                   std::shared_ptr<JobStream> stream;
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
                 [this](const JobsStreamSent& i_sent) {
                   if (const auto stream = streamOf(i_sent.stream)) {
                     sendWaiting(m_hub, m_client, i_sent.stream, *stream);
                   }
                 },
                 [this](JobsCopyEnded& i_ended) {
                   std::shared_ptr<JobPush> copy;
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

}  // namespace iv::adbdevicejobs
