#include "iv/scrcpy/core/ServerLog.h"

#include <utility>

#include "iv/scrcpy/core/DisplayList.h"

namespace iv::scrcpy {

void ServerLog::add(const std::span<const std::byte> i_bytes) {
  for (const std::byte byte : i_bytes) {
    if (byte == std::byte{'\n'}) {
      addLine(std::exchange(m_partial, {}));
    } else {
      m_partial.push_back(static_cast<char>(byte));
    }
  }
}

void ServerLog::finish() {
  if (!m_partial.empty()) {
    addLine(std::exchange(m_partial, {}));
  }
  m_ended = true;
}

std::optional<std::string> ServerLog::reason() const {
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

void ServerLog::addLine(std::string i_line) {
  while (!i_line.empty() && i_line.back() == '\r') {
    i_line.pop_back();
  }
  if (const auto error = DisplayList::serverError(i_line); error && !m_error) {
    m_error = *error;
  }
  m_lines.push_back(std::move(i_line));
  if (m_lines.size() > KEPT_LINES) {
    m_lines.pop_front();
  }
}

}  // namespace iv::scrcpy
