#include "ShellSession.h"

#include <utility>

namespace iv::terminal {

ShellSession::ShellSession(ShellRequest i_request)
    : m_request(std::move(i_request)) {}

void ShellSession::cancel() {
  std::shared_ptr<ports::ShellChannel> channel;
  {
    const std::lock_guard lock(m_mutex);
    m_cancelled = true;
    channel = m_channel;
  }
  if (channel) {
    channel->cancel();
  }
  m_cv.notify_all();
}

bool ShellSession::cancelled() const {
  const std::lock_guard lock(m_mutex);
  return m_cancelled;
}

void ShellSession::setChannel(std::shared_ptr<ports::ShellChannel> i_channel) {
  bool cancelNow = false;
  {
    const std::lock_guard lock(m_mutex);
    m_channel = std::move(i_channel);
    cancelNow = m_cancelled && m_channel != nullptr;
  }
  if (cancelNow) {
    m_channel->cancel();
  }
  m_cv.notify_all();
}

void ShellSession::finish() {
  {
    const std::lock_guard lock(m_mutex);
    m_done = true;
  }
  m_cv.notify_all();
}

void ShellSession::enqueue(const std::string& i_bytes) {
  {
    const std::lock_guard lock(m_mutex);
    if (m_cancelled || m_done) {
      return;
    }
    m_bytes += i_bytes;
  }
  m_cv.notify_all();
}

void ShellSession::enqueueSize(const uint16_t i_cols, const uint16_t i_rows) {
  {
    const std::lock_guard lock(m_mutex);
    if (m_cancelled || m_done) {
      return;
    }
    m_size = std::pair{i_cols, i_rows};
  }
  m_cv.notify_all();
}

bool ShellSession::waitWork(const std::chrono::milliseconds i_gap,
                            Work& o_work) {
  std::unique_lock lock(m_mutex);
  while (true) {
    if (m_cancelled || m_done) {
      return false;
    }
    const auto now = std::chrono::steady_clock::now();
    const bool sizeReady = m_size.has_value() && now >= m_lastSize + i_gap;
    if (m_channel && (!m_bytes.empty() || sizeReady)) {
      o_work.bytes = std::exchange(m_bytes, {});
      o_work.channel = m_channel;
      if (sizeReady) {
        o_work.size = std::exchange(m_size, std::nullopt);
        m_lastSize = now;
      }
      return true;
    }
    if (m_channel && m_size.has_value()) {
      m_cv.wait_until(lock, m_lastSize + i_gap);
    } else {
      m_cv.wait(lock);
    }
  }
}

void ShellSession::setThreads(std::thread i_reader, std::thread i_writer) {
  m_reader = std::move(i_reader);
  m_writer = std::move(i_writer);
}

void ShellSession::join() {
  if (m_reader.joinable()) {
    m_reader.join();
  }
  if (m_writer.joinable()) {
    m_writer.join();
  }
}

}  // namespace iv::terminal
