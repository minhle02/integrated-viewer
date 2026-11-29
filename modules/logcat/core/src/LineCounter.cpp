#include "iv/logcat/core/LineCounter.h"

#include <algorithm>

namespace iv::logcat {
namespace {

constexpr std::byte NEWLINE{'\n'};

}  // namespace

void LineCounter::feed(const std::span<const std::byte> i_chunk) {
  if (i_chunk.empty()) {
    return;
  }
  m_newlineCount += static_cast<uint64_t>(std::ranges::count(i_chunk, NEWLINE));
  m_hasPartialLine = i_chunk.back() != NEWLINE;
}

uint64_t LineCounter::lineCount() const {
  return m_newlineCount + (m_hasPartialLine ? 1U : 0U);
}

}  // namespace iv::logcat
