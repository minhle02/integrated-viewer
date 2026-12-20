#include "ServerLog.h"

#include <algorithm>
#include <utility>

namespace iv::scrcpy {

void ServerLog::add(const std::span<const std::byte> i_bytes) {
  const std::lock_guard lock(m_mutex);
  for (const std::byte byte : i_bytes) {
    if (byte == std::byte{'\n'}) {
      addLine(std::exchange(m_partial, {}));
    } else {
      m_partial.push_back(static_cast<char>(byte));
    }
  }
}

void ServerLog::finish() {
  {
    const std::lock_guard lock(m_mutex);
    if (!m_partial.empty()) {
      addLine(std::exchange(m_partial, {}));
    }
    m_ended = true;
  }
  m_changed.notify_all();
}

bool ServerLog::isEnded() {
  const std::lock_guard lock(m_mutex);
  return m_ended;
}

bool ServerLog::waitEnded(const std::chrono::milliseconds i_limit) {
  std::unique_lock lock(m_mutex);
  return m_changed.wait_for(lock, i_limit, [this] { return m_ended; });
}

std::optional<std::string> ServerLog::reason() {
  const std::lock_guard lock(m_mutex);
  if (m_error) {
    return m_error;
  }
  for (auto line = m_lines.rbegin(); line != m_lines.rend(); ++line) {
    if (!line->empty()) {
      return *line;
    }
  }
  return std::nullopt;
}

std::vector<Display> ServerLog::displays() {
  const std::lock_guard lock(m_mutex);
  return m_displays;
}

void ServerLog::addLine(std::string i_line) {
  while (!i_line.empty() && i_line.back() == '\r') {
    i_line.pop_back();
  }
  if (const auto error = DisplayList::serverError(i_line); error && !m_error) {
    m_error = *error;
  }
  if (const auto display = DisplayList::parse(i_line)) {
    m_displays.push_back(*display);
  }
  m_lines.push_back(std::move(i_line));
  if (m_lines.size() > KEPT_LINES) {
    m_lines.pop_front();
  }
}

}  // namespace iv::scrcpy
