#include "iv/scrcpy/app/MirrorPluginDevice.h"

#include <charconv>
#include <string_view>
#include <utility>

namespace iv::scrcpy {
namespace {

// The numbers of the plugins are not those of Android: they are mapped.
KeyAction keyActionOf(const plugin::KeyAction i_action) {
  return i_action == plugin::KEY_ACTION_UP ? KEY_ACTION_UP : KEY_ACTION_DOWN;
}

TouchAction touchActionOf(const plugin::TouchAction i_action) {
  switch (i_action) {
    case plugin::TOUCH_ACTION_MOVE:
      return TOUCH_ACTION_MOVE;
    case plugin::TOUCH_ACTION_UP:
      return TOUCH_ACTION_UP;
    case plugin::TOUCH_ACTION_DOWN:
    case plugin::TOUCH_ACTION_MAX:
      break;
  }
  return TOUCH_ACTION_DOWN;
}

plugin::ExecStatus execStatusOf(const ShellStatus i_status) {
  switch (i_status) {
    case SHELL_STATUS_OK:
      return plugin::EXEC_STATUS_OK;
    case SHELL_STATUS_TIMEOUT:
      return plugin::EXEC_STATUS_TIMEOUT;
    case SHELL_STATUS_NO_DEVICE:
      return plugin::EXEC_STATUS_NO_DEVICE;
    case SHELL_STATUS_FAILED:
    case SHELL_STATUS_MAX:
      break;
  }
  return plugin::EXEC_STATUS_FAILED;
}

// A stream of the mirror, as the plugins see it.
class PluginStream final : public plugin::DeviceStream {
 public:
  explicit PluginStream(std::shared_ptr<MirrorStream> i_stream)
      : m_stream(std::move(i_stream)) {}
  // A stream that Lua no longer holds ends.
  ~PluginStream() override { m_stream->close(); }
  PluginStream(const PluginStream&) = delete;
  PluginStream& operator=(const PluginStream&) = delete;

  plugin::StreamPhase phase() const override {
    switch (m_stream->state()) {
      case STREAM_STATE_OPENING:
        return plugin::STREAM_PHASE_OPENING;
      case STREAM_STATE_OPEN:
        return plugin::STREAM_PHASE_OPEN;
      case STREAM_STATE_ENDED:
      case STREAM_STATE_MAX:
        break;
    }
    return plugin::STREAM_PHASE_ENDED;
  }
  plugin::StreamError error() const override {
    switch (m_stream->fault()) {
      case STREAM_FAULT_NONE:
        return plugin::STREAM_ERROR_NONE;
      case STREAM_FAULT_NO_DEVICE:
        return plugin::STREAM_ERROR_NO_DEVICE;
      case STREAM_FAULT_FAILED:
      case STREAM_FAULT_MAX:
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
  static StreamOutput outputOf(const plugin::StreamChannel i_channel) {
    return i_channel == plugin::STREAM_CHANNEL_STDERR ? STREAM_OUTPUT_STDERR
                                                      : STREAM_OUTPUT_STDOUT;
  }

  std::shared_ptr<MirrorStream> m_stream;
};

// A copy of a plugin's file, as the plugins see it.
class PluginJob final : public plugin::DeviceJob {
 public:
  explicit PluginJob(std::shared_ptr<const MirrorPush> i_push)
      : m_push(std::move(i_push)) {}

  plugin::JobStatus status() const override {
    switch (m_push->status()) {
      case PUSH_STATUS_OK:
        return plugin::JOB_STATUS_OK;
      case PUSH_STATUS_NO_DEVICE:
        return plugin::JOB_STATUS_NO_DEVICE;
      case PUSH_STATUS_FAILED:
        return plugin::JOB_STATUS_FAILED;
      case PUSH_STATUS_RUNNING:
      case PUSH_STATUS_MAX:
        break;
    }
    return plugin::JOB_STATUS_RUNNING;
  }
  std::string message() const override { return m_push->message(); }

 private:
  std::shared_ptr<const MirrorPush> m_push;
};

// The target of an address that the plugin checked: "tcp:<port>" or
// "localabstract:<name>".
StreamTarget targetOf(const std::string& i_address) {
  constexpr std::string_view TCP = "tcp:";
  constexpr std::string_view LOCAL = "localabstract:";
  if (i_address.starts_with(TCP)) {
    uint16_t port = 0U;
    const char* const first = i_address.data() + TCP.size();
    std::from_chars(first, i_address.data() + i_address.size(), port);
    return {STREAM_KIND_TCP, {}, port};
  }
  std::string name =
      i_address.starts_with(LOCAL) ? i_address.substr(LOCAL.size()) : i_address;
  return {STREAM_KIND_LOCAL_ABSTRACT, std::move(name), 0U};
}

}  // namespace

MirrorPluginDevice::MirrorPluginDevice(mvu::Dispatch<MirrorMsg> i_dispatch,
                                       ExecInbox& o_inbox)
    : m_dispatch(std::move(i_dispatch)), m_inbox(o_inbox) {}

void MirrorPluginDevice::key(const plugin::KeyAction i_action,
                             const uint32_t i_code) {
  m_dispatch.send(PluginKey{keyActionOf(i_action), i_code});
}

void MirrorPluginDevice::touch(const plugin::TouchAction i_action,
                               const float i_x, const float i_y,
                               const uint64_t i_pointer) {
  m_dispatch.send(PluginTouch{touchActionOf(i_action), i_x, i_y, i_pointer});
}

void MirrorPluginDevice::text(std::string i_utf8) {
  m_dispatch.send(PluginText{std::move(i_utf8)});
}

void MirrorPluginDevice::shell(std::string i_command) {
  m_dispatch.send(PluginShell{std::move(i_command)});
}

uint64_t MirrorPluginDevice::exec(std::string i_command,
                                  const std::chrono::milliseconds i_time) {
  const uint64_t ticket = ++m_lastTicket;
  m_dispatch.send(PluginExec{ticket, std::move(i_command), i_time});
  return ticket;
}

std::vector<plugin::ExecDone> MirrorPluginDevice::takeExecDone() {
  std::vector<plugin::ExecDone> out;
  for (ShellDone& done : m_inbox.take()) {
    out.push_back({done.ticket, execStatusOf(done.status),
                   std::move(done.output)});
  }
  return out;
}

std::shared_ptr<plugin::DeviceStream> MirrorPluginDevice::spawn(
    std::string i_command) {
  return open({STREAM_KIND_PROCESS, std::move(i_command), 0U});
}

std::shared_ptr<plugin::DeviceStream> MirrorPluginDevice::connect(
    std::string i_address) {
  return open(targetOf(i_address));
}

std::shared_ptr<plugin::DeviceStream> MirrorPluginDevice::open(
    StreamTarget i_target) {
  std::erase_if(m_streams, [](const std::weak_ptr<MirrorStream>& i_stream) {
    const auto stream = i_stream.lock();
    return !stream || stream->state() == STREAM_STATE_ENDED;
  });
  if (m_streams.size() >= MOST_STREAMS) {
    return nullptr;
  }
  auto stream = std::make_shared<MirrorStream>();
  m_streams.push_back(stream);
  m_dispatch.send(PluginOpenStream{stream, std::move(i_target)});
  return std::make_shared<PluginStream>(std::move(stream));
}

std::shared_ptr<plugin::DeviceJob> MirrorPluginDevice::push(
    std::shared_ptr<const base::ByteSource> i_data, std::string i_path,
    const uint32_t i_mode) {
  auto push = std::make_shared<MirrorPush>();
  m_dispatch.send(
      PluginPush{push, std::move(i_data), std::move(i_path), i_mode});
  return std::make_shared<PluginJob>(std::move(push));
}

}  // namespace iv::scrcpy
