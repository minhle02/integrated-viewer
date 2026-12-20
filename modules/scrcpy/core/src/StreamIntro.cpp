#include "iv/scrcpy/core/StreamIntro.h"

#include <algorithm>

namespace iv::scrcpy {
namespace {

uint32_t bigEndian(const std::span<const std::byte> i_bytes) {
  uint32_t value = 0U;
  for (size_t index = 0U; index < 4U; ++index) {
    value = (value << 8U) | static_cast<uint32_t>(i_bytes[index]);
  }
  return value;
}

}  // namespace

size_t StreamIntro::feed(const std::span<const std::byte> i_bytes) {
  const size_t count = std::min(SIZE - m_have, i_bytes.size());
  std::ranges::copy(i_bytes.first(count),
                    m_bytes.begin() + static_cast<std::ptrdiff_t>(m_have));
  m_have += count;
  if (m_have == SIZE && m_name.empty()) {
    // The name is as long as it is, then zeros.
    for (size_t index = 1U; index <= NAME_SIZE; ++index) {
      if (m_bytes[index] == std::byte{0}) {
        break;
      }
      m_name.push_back(static_cast<char>(m_bytes[index]));
    }
  }
  return count;
}

bool StreamIntro::isDone() const { return m_have == SIZE; }

const std::string& StreamIntro::deviceName() const { return m_name; }

uint32_t StreamIntro::codecId() const {
  return bigEndian(std::span(m_bytes).subspan(1U + NAME_SIZE));
}

uint32_t StreamIntro::width() const {
  return bigEndian(std::span(m_bytes).subspan(1U + NAME_SIZE + 4U));
}

uint32_t StreamIntro::height() const {
  return bigEndian(std::span(m_bytes).subspan(1U + NAME_SIZE + 8U));
}

}  // namespace iv::scrcpy
