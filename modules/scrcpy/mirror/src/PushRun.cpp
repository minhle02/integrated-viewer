#include "PushRun.h"

#include <cstddef>
#include <exception>
#include <span>
#include <utility>

#include "iv/base/Log.h"

namespace iv::scrcpy {
namespace {

// The bytes of a copy, which give nothing once the copy has ended: the device
// link then stops.
class EndableSource final : public base::ByteSource {
 public:
  EndableSource(const base::ByteSource& i_data, const MirrorPush& i_push,
                const std::stop_token& i_stop)
      : m_data(i_data), m_push(i_push), m_stop(i_stop) {}

  uint64_t size() const override { return m_data.size(); }

  size_t read(const uint64_t i_offset,
              const std::span<std::byte> o_buffer) const override {
    if (m_stop.stop_requested() || m_push.status() != PUSH_STATUS_RUNNING) {
      return 0U;
    }
    return m_data.read(i_offset, o_buffer);
  }

 private:
  const base::ByteSource& m_data;
  const MirrorPush& m_push;
  const std::stop_token& m_stop;
};

}  // namespace

PushRun::PushRun(const MirrorContext& i_context) : m_context(i_context) {}

PushRun::~PushRun() {
  if (m_thread.joinable()) {
    m_thread.request_stop();
  }
  endAll();
  // The jthread joins as it goes.
}

void PushRun::add(std::string i_serial, std::shared_ptr<MirrorPush> i_push,
                  std::shared_ptr<const base::ByteSource> i_data,
                  std::string i_path, const uint32_t i_mode) {
  {
    const std::lock_guard lock(m_mutex);
    m_waiting.push_back(Copy{std::move(i_serial), std::move(i_push),
                             std::move(i_data), std::move(i_path), i_mode});
    if (!m_thread.joinable()) {
      m_thread =
          std::jthread([this](const std::stop_token& i_stop) { work(i_stop); });
    }
  }
  m_changed.notify_all();
}

void PushRun::endAll() {
  std::deque<Copy> waiting;
  {
    const std::lock_guard lock(m_mutex);
    waiting = std::move(m_waiting);
    m_waiting.clear();
    if (m_running) {
      m_running->end(PUSH_STATUS_NO_DEVICE);
    }
  }
  for (const Copy& copy : waiting) {
    copy.push->end(PUSH_STATUS_NO_DEVICE);
  }
  m_changed.notify_all();
}

void PushRun::work(const std::stop_token& i_stop) {
  try {
    while (true) {
      Copy copy;
      {
        std::unique_lock lock(m_mutex);
        if (!m_changed.wait(lock, i_stop,
                            [this] { return !m_waiting.empty(); })) {
          return;
        }
        copy = std::move(m_waiting.front());
        m_waiting.pop_front();
        m_running = copy.push;
      }
      const EndableSource source(*copy.data, *copy.push, i_stop);
      const auto pushed =
          m_context.link->push(copy.serial, source, copy.path, copy.mode);
      // An end before this one, by endAll, is kept.
      const bool changed =
          pushed ? copy.push->end(PUSH_STATUS_OK)
                 : copy.push->end(PUSH_STATUS_FAILED, pushed.error().message);
      {
        const std::lock_guard lock(m_mutex);
        m_running.reset();
      }
      if (changed && m_context.wake) {
        m_context.wake();
      }
    }
  } catch (const std::exception& failure) {
    IV_LOG_FATAL("unrecoverable failure in the push thread: {}",
                 failure.what());
    std::terminate();
  }
}

}  // namespace iv::scrcpy
