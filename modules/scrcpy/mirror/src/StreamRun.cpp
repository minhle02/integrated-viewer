#include "StreamRun.h"

#include <chrono>
#include <cstddef>
#include <exception>
#include <expected>
#include <span>
#include <utility>
#include <vector>

#include "iv/base/Log.h"

namespace iv::scrcpy {
namespace {

constexpr size_t READ_SIZE = size_t{16} << 10U;
// How long a read waits, before it looks whether the run was cancelled.
constexpr std::chrono::milliseconds READ_WAIT{200};

std::expected<std::unique_ptr<ports::ProcessChannel>, base::Error> openOf(
    ports::DeviceLink& o_link, const std::string& i_serial,
    const StreamTarget& i_target) {
  if (i_target.kind == STREAM_KIND_PROCESS) {
    return o_link.spawn(i_serial, i_target.text);
  }
  auto opened = i_target.kind == STREAM_KIND_TCP
                    ? o_link.connectTcp(i_serial, i_target.port)
                    : o_link.connect(i_serial, i_target.text);
  if (!opened) {
    return std::unexpected(std::move(opened.error()));
  }
  return std::make_unique<ports::PlainProcess>(std::move(*opened));
}

// Runs the body of a thread. A failure that cannot be recovered from ends the
// app, as in the other runs.
template <typename F>
void guarded(F&& i_body) {
  try {
    std::forward<F>(i_body)();
  } catch (const std::exception& failure) {
    IV_LOG_FATAL("unrecoverable failure in a stream thread: {}",
                 failure.what());
    std::terminate();
  }
}

}  // namespace

std::shared_ptr<StreamRun> StreamRun::start(
    const MirrorContext& i_context, std::string i_serial,
    std::shared_ptr<MirrorStream> i_stream, StreamTarget i_target) {
  auto run = std::make_shared<StreamRun>(
      i_context, std::move(i_serial), std::move(i_stream), std::move(i_target));
  run->begin();
  return run;
}

StreamRun::StreamRun(const MirrorContext& i_context, std::string i_serial,
                     std::shared_ptr<MirrorStream> i_stream,
                     StreamTarget i_target)
    : m_context(i_context),
      m_serial(std::move(i_serial)),
      m_stream(std::move(i_stream)),
      m_target(std::move(i_target)) {}

StreamRun::~StreamRun() {
  m_stream->end(STREAM_FAULT_NO_DEVICE);
  cancel();
  // The jthreads wait for their threads when they are destroyed.
}

void StreamRun::begin() {
  // The hooks hold no run: one that the service let go does nothing.
  const std::weak_ptr<StreamRun> self = weak_from_this();
  m_stream->setHooks({.wake = m_context.wake,
                      .cancel =
                          [self] {
                            if (const auto run = self.lock()) {
                              run->cancel();
                            }
                          },
                      .startSending =
                          [self] {
                            if (const auto run = self.lock()) {
                              run->startSending();
                            }
                          }});
  m_reader = std::jthread([this] { guarded([this] { read(); }); });
}

void StreamRun::end(const StreamFault i_fault) {
  m_stream->end(i_fault);
  cancel();
}

bool StreamRun::finished() const { return m_readEnded && m_sendEnded; }

void StreamRun::read() {
  auto opened = openOf(*m_context.link, m_serial, m_target);
  if (!opened) {
    IV_LOG_WARNING("a plugin's stream did not open: {}",
                   opened.error().message);
    m_stream->end(STREAM_FAULT_FAILED, opened.error().message);
    m_readEnded = true;
    return;
  }
  const std::shared_ptr<ports::ProcessChannel> channel = std::move(*opened);
  {
    const std::lock_guard lock(m_mutex);
    m_channel = channel;
    if (m_cancelled) {
      channel->cancel();
    }
    if (m_wantSender) {
      m_sendEnded = false;
      m_sender = std::jthread([this] { guarded([this] { send(); }); });
    }
  }
  m_stream->opened(channel->separate());
  std::vector<std::byte> buffer(READ_SIZE);
  while (true) {
    const ports::ProcessRead result = channel->read(buffer, READ_WAIT);
    if (result.size > 0U) {
      const StreamOutput output = result.from == ports::PROCESS_OUTPUT_STDERR
                                      ? STREAM_OUTPUT_STDERR
                                      : STREAM_OUTPUT_STDOUT;
      if (!m_stream->append(output, std::span(buffer).first(result.size))) {
        break;  // the stream ended: what comes is not wanted
      }
    }
    if (result.exitCode) {
      m_stream->exited(*result.exitCode);
    }
    if (result.ended) {
      if (result.error) {
        m_stream->end(STREAM_FAULT_FAILED, result.error->message);
      } else {
        m_stream->end(STREAM_FAULT_NONE);
      }
      break;
    }
    if (m_stream->state() == STREAM_STATE_ENDED) {
      break;
    }
  }
  channel->cancel();
  m_readEnded = true;
}

void StreamRun::send() {
  std::shared_ptr<ports::ProcessChannel> channel;
  {
    const std::lock_guard lock(m_mutex);
    channel = m_channel;
  }
  std::string bytes;
  while (true) {
    const std::optional<bool> inputEnded = m_stream->takeToSend(bytes);
    if (!inputEnded) {
      break;
    }
    if (!bytes.empty()) {
      const auto written = channel->write(std::as_bytes(std::span(bytes)),
                                          m_context.times.streamWrite);
      if (!written) {
        m_stream->end(STREAM_FAULT_FAILED, written.error().message);
        channel->cancel();
        break;
      }
    }
    if (*inputEnded) {
      static_cast<void>(channel->closeInput(m_context.times.streamWrite));
      break;
    }
  }
  m_sendEnded = true;
}

void StreamRun::startSending() {
  const std::lock_guard lock(m_mutex);
  if (m_sender.joinable() || m_wantSender) {
    return;
  }
  if (!m_channel) {
    m_wantSender = true;  // the reader starts it once the channel is open
    return;
  }
  m_sendEnded = false;
  m_sender = std::jthread([this] { guarded([this] { send(); }); });
}

void StreamRun::cancel() {
  std::shared_ptr<ports::ProcessChannel> channel;
  {
    const std::lock_guard lock(m_mutex);
    m_cancelled = true;
    channel = m_channel;
  }
  if (channel) {
    channel->cancel();
  }
}

}  // namespace iv::scrcpy
