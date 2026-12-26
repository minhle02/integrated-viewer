#include "WindowAdbDeviceChannel.h"

#include <charconv>
#include <string_view>
#include <utility>

#include "iv/adbdevicejobs/AdbDeviceJobsUpdate.h"
#include "iv/adbdevicejobs/JobPush.h"

namespace iv::apps {
namespace {

namespace jobs = adbdevicejobs;

plugin::ExecStatus execStatusOf(const jobs::ShellStatus i_status) {
  switch (i_status) {
    case jobs::SHELL_STATUS_OK:
      return plugin::EXEC_STATUS_OK;
    case jobs::SHELL_STATUS_TIMEOUT:
      return plugin::EXEC_STATUS_TIMEOUT;
    case jobs::SHELL_STATUS_NO_DEVICE:
      return plugin::EXEC_STATUS_NO_DEVICE;
    case jobs::SHELL_STATUS_FAILED:
    case jobs::SHELL_STATUS_MAX:
      break;
  }
  return plugin::EXEC_STATUS_FAILED;
}

// A stream of the device jobs, as the plugins see it.
class PluginStream final : public plugin::DeviceStream {
 public:
  explicit PluginStream(std::shared_ptr<jobs::JobStream> i_stream)
      : m_stream(std::move(i_stream)) {}
  // A stream that Lua no longer holds ends.
  ~PluginStream() override { m_stream->close(); }
  PluginStream(const PluginStream&) = delete;
  PluginStream& operator=(const PluginStream&) = delete;

  plugin::StreamPhase phase() const override {
    switch (m_stream->state()) {
      case jobs::STREAM_STATE_OPENING:
        return plugin::STREAM_PHASE_OPENING;
      case jobs::STREAM_STATE_OPEN:
        return plugin::STREAM_PHASE_OPEN;
      case jobs::STREAM_STATE_ENDED:
      case jobs::STREAM_STATE_MAX:
        break;
    }
    return plugin::STREAM_PHASE_ENDED;
  }
  plugin::StreamError error() const override {
    switch (m_stream->fault()) {
      case jobs::STREAM_FAULT_NONE:
        return plugin::STREAM_ERROR_NONE;
      case jobs::STREAM_FAULT_NO_DEVICE:
        return plugin::STREAM_ERROR_NO_DEVICE;
      case jobs::STREAM_FAULT_FAILED:
      case jobs::STREAM_FAULT_MAX:
        break;
    }
    return plugin::STREAM_ERROR_FAILED;
  }
  std::string message() const override { return m_stream->message(); }
  std::optional<int32_t> exitCode() const override {
    return m_stream->exitCode();
  }
  size_t waiting(const plugin::StreamChannel i_channel) const override {
    return m_stream->waiting(outputOf(i_channel));
  }
  bool drained(const plugin::StreamChannel i_channel) const override {
    return m_stream->drained(outputOf(i_channel));
  }
  std::string take(const plugin::StreamChannel i_channel,
                   const size_t i_most) override {
    return m_stream->take(outputOf(i_channel), i_most);
  }
  bool hasLine(const plugin::StreamChannel i_channel) const override {
    return m_stream->hasLine(outputOf(i_channel));
  }
  std::optional<std::string> takeLine(
      const plugin::StreamChannel i_channel) override {
    return m_stream->takeLine(outputOf(i_channel));
  }
  bool canWrite() const override { return m_stream->canSend(); }
  void write(const std::string_view i_bytes) override {
    m_stream->send(i_bytes);
  }
  void closeInput() override { m_stream->closeInput(); }
  void close() override { m_stream->close(); }

 private:
  static jobs::StreamOutput outputOf(const plugin::StreamChannel i_channel) {
    return i_channel == plugin::STREAM_CHANNEL_STDERR
               ? jobs::STREAM_OUTPUT_STDERR
               : jobs::STREAM_OUTPUT_STDOUT;
  }

  std::shared_ptr<jobs::JobStream> m_stream;
};

// A copy of a plugin's file, as the plugins see it.
class PluginJob final : public plugin::DeviceJob {
 public:
  explicit PluginJob(std::shared_ptr<const jobs::JobPush> i_push)
      : m_push(std::move(i_push)) {}

  plugin::JobStatus status() const override {
    switch (m_push->status()) {
      case jobs::PUSH_STATUS_OK:
        return plugin::JOB_STATUS_OK;
      case jobs::PUSH_STATUS_NO_DEVICE:
        return plugin::JOB_STATUS_NO_DEVICE;
      case jobs::PUSH_STATUS_FAILED:
        return plugin::JOB_STATUS_FAILED;
      case jobs::PUSH_STATUS_RUNNING:
      case jobs::PUSH_STATUS_MAX:
        break;
    }
    return plugin::JOB_STATUS_RUNNING;
  }
  std::string message() const override { return m_push->message(); }

 private:
  std::shared_ptr<const jobs::JobPush> m_push;
};

// The target of an address that the plugin checked: "tcp:<port>" or
// "localabstract:<name>".
jobs::StreamTarget targetOf(const std::string& i_address) {
  constexpr std::string_view TCP = "tcp:";
  constexpr std::string_view LOCAL = "localabstract:";
  if (i_address.starts_with(TCP)) {
    uint16_t port = 0U;
    const char* const first = i_address.data() + TCP.size();
    std::from_chars(first, i_address.data() + i_address.size(), port);
    return {jobs::STREAM_KIND_TCP, {}, port};
  }
  std::string name =
      i_address.starts_with(LOCAL) ? i_address.substr(LOCAL.size()) : i_address;
  return {jobs::STREAM_KIND_LOCAL_ABSTRACT, std::move(name), 0U};
}

}  // namespace

WindowAdbDeviceChannel::WindowAdbDeviceChannel(
    adbdevicejobs::AdbDeviceJobsHub& o_hub,
    std::function<std::optional<std::string>()> i_serial,
    std::function<void()> i_wake)
    : m_serial(std::move(i_serial)), m_client(o_hub, std::move(i_wake)) {}

bool WindowAdbDeviceChannel::ready() const { return m_serial().has_value(); }

std::optional<std::string> WindowAdbDeviceChannel::follow() {
  std::optional<std::string> serial = m_serial();
  if (serial != m_followed) {
    m_client.endAll();
    m_followed = serial;
  }
  return serial;
}

void WindowAdbDeviceChannel::shell(std::string i_command) {
  if (const auto serial = follow()) {
    m_client.shell(*serial, i_command);
  }
}

uint64_t WindowAdbDeviceChannel::exec(std::string i_command,
                                      const std::chrono::milliseconds i_time) {
  const uint64_t ticket = ++m_lastTicket;
  const auto serial = follow();
  if (!serial || i_command.empty()) {
    m_refused.push_back({ticket, plugin::EXEC_STATUS_NO_DEVICE, {}});
    return ticket;
  }
  m_client.exec(*serial, i_command, ticket, i_time);
  return ticket;
}

std::vector<plugin::ExecDone> WindowAdbDeviceChannel::takeExecDone() {
  // Called in each frame: a device that went ends its work here too.
  follow();
  std::vector<plugin::ExecDone> out = std::exchange(m_refused, {});
  for (jobs::ShellDone& done : m_client.takeShellDone()) {
    out.push_back(
        {done.ticket, execStatusOf(done.status), std::move(done.output)});
  }
  return out;
}

std::shared_ptr<plugin::DeviceStream> WindowAdbDeviceChannel::spawn(
    std::string i_command) {
  return open({jobs::STREAM_KIND_PROCESS, std::move(i_command), 0U});
}

std::shared_ptr<plugin::DeviceStream> WindowAdbDeviceChannel::openTunnel(
    std::string i_address) {
  return open(targetOf(i_address));
}

std::shared_ptr<plugin::DeviceStream> WindowAdbDeviceChannel::open(
    const jobs::StreamTarget& i_target) {
  std::erase_if(m_streams, [](const std::weak_ptr<jobs::JobStream>& i_stream) {
    const auto stream = i_stream.lock();
    return !stream || stream->state() == jobs::STREAM_STATE_ENDED;
  });
  if (m_streams.size() >= MOST_STREAMS) {
    return nullptr;
  }
  auto stream = std::make_shared<jobs::JobStream>();
  if (const auto serial = follow()) {
    m_streams.push_back(stream);
    m_client.openStream(*serial, stream, i_target);
  } else {
    stream->end(jobs::STREAM_FAULT_NO_DEVICE);
  }
  return std::make_shared<PluginStream>(std::move(stream));
}

std::shared_ptr<plugin::DeviceJob> WindowAdbDeviceChannel::push(
    std::shared_ptr<const base::ByteSource> i_data, std::string i_path,
    const uint32_t i_mode) {
  auto push = std::make_shared<jobs::JobPush>();
  if (const auto serial = follow()) {
    m_client.push(*serial, push, std::move(i_data), i_path, i_mode);
  } else {
    push->end(jobs::PUSH_STATUS_NO_DEVICE);
  }
  return std::make_shared<PluginJob>(std::move(push));
}

}  // namespace iv::apps
