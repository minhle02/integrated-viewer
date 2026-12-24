#include "MirrorRun.h"

#include <algorithm>
#include <chrono>
#include <exception>
#include <format>
#include <mutex>
#include <random>
#include <utility>
#include <variant>
#include <vector>

#include "iv/base/ByteSource.h"
#include "iv/base/Log.h"
#include "iv/base/ReadResult.h"
#include "iv/scrcpy/core/ConfigJoiner.h"
#include "iv/scrcpy/core/ControlCodec.h"
#include "iv/scrcpy/core/PacketReader.h"
#include "iv/scrcpy/core/ServerArgs.h"
#include "iv/scrcpy/core/SpsReader.h"
#include "iv/scrcpy/core/StreamIntro.h"

namespace iv::scrcpy {
namespace {

// The server file has one place on the device. Two mirrors of this process
// that start at once, such as the two of the integrated app, would write it
// while the other's server reads it. So one mirror at a time pushes the file
// and starts its server, until the server takes the video channel: by then it
// has read the file.
std::mutex& serverStarts() {
  static std::mutex starts;
  return starts;
}

constexpr size_t READ_SIZE = size_t{64} << 10U;
// How long a read waits when nothing comes: the time to notice a cancel that
// did not wake it.
constexpr std::chrono::milliseconds READ_WAIT{1000};
// How long the control thread waits for a message before it looks at what the
// device sent.
constexpr std::chrono::milliseconds CONTROL_IDLE{50};
// Messages that wait for a control channel that does not take them.
constexpr size_t LARGEST_QUEUE = 4096U;

// A failure that nothing can report: the thread is the last place to say it.
[[noreturn]] void dieOf(const char* const i_thread,
                        const std::exception& i_failure) {
  IV_LOG_FATAL("unrecoverable failure in the {} thread: {}", i_thread,
               i_failure.what());
  std::terminate();
}

base::Error ioError(std::string i_message) {
  return {base::ERROR_CODE_IO, std::move(i_message)};
}

}  // namespace

MirrorRun::MirrorRun(const MirrorContext& i_context, MirrorRequest i_request,
                     std::unique_ptr<MirrorRun> i_before)
    : m_context(i_context),
      m_request(std::move(i_request)),
      m_before(std::move(i_before)) {
  m_thread = std::jthread([this] {
    try {
      std::optional<base::Error> error = work();
      if (isAsked()) {
        error.reset();
      }
      if (m_context.sink != nullptr) {
        m_context.sink->reset();
      }
      cancel();
      m_context.emit(Stopped{m_request.ticket, std::move(error)});
    } catch (const std::exception& failure) {
      dieOf("mirror", failure);
    }
  });
}

MirrorRun::~MirrorRun() {
  requestStop();
  // The members end their threads: the mirror thread first.
}

void MirrorRun::requestStop() {
  bool cancelNow = false;
  {
    const std::lock_guard lock(m_mutex);
    m_asked = true;
    if (m_controlOpen && !m_cancelled) {
      // The control thread sends what waits, and then cancels.
      m_stopRequested = true;
    } else {
      cancelNow = true;
    }
  }
  if (cancelNow) {
    cancel();
  } else {
    m_changed.notify_all();
  }
}

void MirrorRun::enqueue(ControlMessage i_message) {
  {
    const std::lock_guard lock(m_mutex);
    if (!m_controlOpen || m_cancelled || m_stopRequested ||
        m_queue.size() >= LARGEST_QUEUE) {
      return;
    }
    m_queue.push_back(std::move(i_message));
  }
  m_changed.notify_all();
}

void MirrorRun::cancel() {
  std::shared_ptr<ports::LiveSource> shell;
  std::shared_ptr<ports::DeviceChannel> video;
  std::shared_ptr<ports::DeviceChannel> control;
  {
    const std::lock_guard lock(m_mutex);
    m_cancelled = true;
    shell = m_shell;
    video = m_video;
    control = m_control;
  }
  if (shell) {
    shell->cancel();
  }
  if (video) {
    video->cancel();
  }
  if (control) {
    control->cancel();
  }
  m_changed.notify_all();
}

bool MirrorRun::isCancelled() {
  const std::lock_guard lock(m_mutex);
  return m_cancelled;
}

bool MirrorRun::isAsked() {
  const std::lock_guard lock(m_mutex);
  return m_asked;
}

std::string MirrorRun::reasonOr(const std::string& i_default) {
  // The server may still be writing its last words.
  m_log.waitEnded(m_context.times.logGrace);
  return m_log.reason().value_or(i_default);
}

std::optional<base::Error> MirrorRun::work() {
  m_before.reset();  // waits for the run before, which is cancelled
  if (isCancelled()) {
    return std::nullopt;
  }
  if (m_context.sink == nullptr) {
    return ioError("the video decoder is missing");
  }
  const std::string& serial = m_request.serial;

  std::unique_lock starting(serverStarts());
  m_context.emit(PhaseChanged{m_request.ticket, MIRROR_STEP_PUSHING});
  const base::SpanSource server(*m_context.server);
  const auto pushed =
      m_context.link->push(serial, server, std::string(ServerArgs::REMOTE_PATH),
                           ports::DeviceLink::PLAIN_FILE_MODE);
  if (!pushed) {
    return pushed.error();
  }
  if (isCancelled()) {
    return std::nullopt;
  }

  m_context.emit(PhaseChanged{m_request.ticket, MIRROR_STEP_STARTING});
  // A scid keeps the sockets of two mirrors on one device apart. 31 bits, as
  // scrcpy has it.
  std::random_device random;
  const uint32_t scid = random() & 0x7FFFFFFFU;
  auto shell = m_context.link->run(
      serial, ServerArgs::mirror(scid, m_request.displayId, m_request.maxSize));
  if (!shell) {
    return shell.error();
  }
  const std::shared_ptr<ports::LiveSource> shared = std::move(*shell);
  {
    const std::lock_guard lock(m_mutex);
    m_shell = shared;
    if (m_cancelled) {
      shared->cancel();
    }
  }
  m_logThread = std::jthread([this, shared] { readLog(shared); });

  const std::string socket = ServerArgs::socketName(scid);
  // The server accepts the video channel first, and the control channel second.
  auto video = connectWithRetry(socket);
  if (!video) {
    return video.error();
  }
  starting.unlock();
  {
    const std::lock_guard lock(m_mutex);
    m_video = *video;
    if (m_cancelled) {
      (*video)->cancel();
    }
  }
  auto control = connectWithRetry(socket);
  if (!control) {
    return control.error();
  }
  {
    const std::lock_guard lock(m_mutex);
    m_control = *control;
    if (m_cancelled) {
      (*control)->cancel();
    }
  }
  return readVideo(**video);
}

std::expected<std::shared_ptr<ports::DeviceChannel>, base::Error>
MirrorRun::connectWithRetry(const std::string& i_socket) {
  const auto limit =
      std::chrono::steady_clock::now() + m_context.times.connectLimit;
  while (true) {
    if (isCancelled()) {
      return std::unexpected(ioError("the mirror was stopped"));
    }
    auto channel = m_context.link->connect(m_request.serial, i_socket);
    if (channel) {
      return std::shared_ptr<ports::DeviceChannel>(std::move(*channel));
    }
    // A server that has ended will not listen.
    if (m_log.isEnded()) {
      return std::unexpected(
          ioError(reasonOr("the server ended before it could start")));
    }
    if (std::chrono::steady_clock::now() >= limit) {
      return std::unexpected(ioError("the server did not start in time: " +
                                     channel.error().message));
    }
    std::unique_lock lock(m_mutex);
    m_changed.wait_for(lock, m_context.times.retryPause,
                       [this] { return m_cancelled; });
  }
}

std::optional<base::Error> MirrorRun::readVideo(ports::DeviceChannel& o_video) {
  std::vector<std::byte> buffer(READ_SIZE);
  StreamIntro intro;
  PacketReader reader;
  ConfigJoiner joiner;
  SpsInfo current;
  bool started = false;
  while (true) {
    const auto result = o_video.read(buffer, READ_WAIT);
    if (isCancelled()) {
      return std::nullopt;
    }
    if (!result) {
      return result.error();
    }
    if (result->state == base::READ_STATE_TIMEOUT) {
      continue;
    }
    if (result->state == base::READ_STATE_END) {
      return ioError(reasonOr(started ? "the connection to the device ended"
                                      : "the device sent no video"));
    }
    std::span<const std::byte> bytes =
        std::span<const std::byte>(buffer).first(result->size);
    if (!intro.isDone()) {
      bytes = bytes.subspan(intro.feed(bytes));
      if (!intro.isDone()) {
        continue;
      }
      if (intro.codecId() != StreamIntro::CODEC_H264) {
        return ioError("the device does not send H.264 video");
      }
    }
    auto units = reader.feed(bytes);
    if (!units) {
      return units.error();
    }
    for (Unit& unit : *units) {
      if (const auto* const session = std::get_if<Session>(&unit)) {
        if (session->width == 0U || session->height == 0U) {
          return ioError("the device sent a video of no size");
        }
        if (!started) {
          // The first size: the mirror has begun.
          started = true;
          m_width = session->width;
          m_height = session->height;
          {
            const std::lock_guard lock(m_mutex);
            m_controlOpen = true;
          }
          m_controlThread = std::jthread([this] { controlLoop(); });
          m_context.emit(
              Started{m_request.ticket, intro.deviceName(), m_width, m_height});
        } else if (session->width != m_width || session->height != m_height) {
          m_width = session->width;
          m_height = session->height;
          m_context.emit(VideoSized{m_request.ticket, m_width, m_height});
        }
        continue;
      }
      if (!started) {
        return ioError("unexpected packet (not a session header)");
      }
      Packet& packet = std::get<Packet>(unit);
      if (packet.isConfig) {
        if (auto info = SpsReader::read(packet.bytes)) {
          current = std::move(*info);
        }
      }
      auto joined = joiner.join(std::move(packet));
      if (!joined) {
        continue;
      }
      ports::VideoPacket out;
      out.bytes = std::move(joined->bytes);
      out.pts = joined->pts;
      out.isKeyFrame = joined->isKeyFrame;
      out.codec = current.codec;
      out.width = m_width;
      out.height = m_height;
      if (auto taken = m_context.sink->push(std::move(out)); !taken) {
        return taken.error();
      }
    }
  }
}

void MirrorRun::readLog(const std::shared_ptr<ports::LiveSource>& i_shell) {
  std::vector<std::byte> buffer(READ_SIZE);
  while (!isCancelled()) {
    const auto result = i_shell->read(buffer, READ_WAIT);
    if (!result || result->state == base::READ_STATE_END) {
      break;
    }
    if (result->state == base::READ_STATE_DATA) {
      m_log.add(std::span<const std::byte>(buffer).first(result->size));
    }
  }
  m_log.finish();
}

void MirrorRun::controlLoop() {
  std::shared_ptr<ports::DeviceChannel> control;
  {
    const std::lock_guard lock(m_mutex);
    control = m_control;
  }
  std::vector<std::byte> buffer(READ_SIZE);
  while (true) {
    std::deque<ControlMessage> batch;
    bool stopping = false;
    {
      std::unique_lock lock(m_mutex);
      m_changed.wait_for(lock, CONTROL_IDLE, [this] {
        return m_cancelled || m_stopRequested || !m_queue.empty();
      });
      if (m_cancelled) {
        break;
      }
      batch = std::exchange(m_queue, {});
      stopping = m_stopRequested;
    }
    bool broken = false;
    for (const ControlMessage& message : batch) {
      const auto written = control->write(ControlCodec::encode(message),
                                          m_context.times.controlWrite);
      if (!written) {
        IV_LOG_WARNING("cannot write to the control channel: {}",
                       written.error().message);
        broken = true;
        break;
      }
    }
    if (broken || stopping) {
      break;
    }
    // What the device sends back is not used, and is read so that it does not
    // pile up.
    while (true) {
      const auto result = control->read(buffer, std::chrono::milliseconds(0));
      if (!result || result->state != base::READ_STATE_DATA) {
        broken = !result || result->state == base::READ_STATE_END;
        break;
      }
    }
    if (broken) {
      break;
    }
  }
  {
    const std::lock_guard lock(m_mutex);
    m_controlOpen = false;
  }
  // The mirror is over, whatever the reason.
  cancel();
}

}  // namespace iv::scrcpy
