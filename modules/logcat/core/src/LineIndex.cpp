#include "iv/logcat/core/LineIndex.h"

#include <algorithm>
#include <iterator>

namespace iv::logcat {
namespace {

constexpr uint64_t LINES_PER_CHECKPOINT = 64U;
constexpr std::byte NEWLINE{'\n'};

}  // namespace

void LineIndex::feed(const std::span<const std::byte> i_chunk) {
  if (i_chunk.empty()) {
    return;
  }
  for (auto found = std::ranges::find(i_chunk, NEWLINE); found != i_chunk.end();
       found = std::ranges::find(std::next(found), i_chunk.end(), NEWLINE)) {
    ++m_newlineCount;
    if (m_newlineCount % LINES_PER_CHECKPOINT == 0U) {
      // The next line starts after this newline.
      m_checkpoints.push_back(
          m_byteCount + static_cast<uint64_t>(found - i_chunk.begin()) + 1U);
    }
  }
  m_byteCount += i_chunk.size();
  m_hasPartialLine = i_chunk.back() != NEWLINE;
}

uint64_t LineIndex::lineCount() const {
  return m_newlineCount + (m_hasPartialLine ? 1U : 0U);
}

std::optional<LineLocation> LineIndex::locate(
    const uint64_t i_lineNumber) const {
  if (i_lineNumber >= lineCount()) {
    return std::nullopt;
  }
  const size_t group = static_cast<size_t>(i_lineNumber / LINES_PER_CHECKPOINT);
  const uint64_t endOffset = group + 1U < m_checkpoints.size()
                                 ? m_checkpoints[group + 1U]
                                 : m_byteCount;
  return LineLocation{
      m_checkpoints[group], endOffset,
      static_cast<uint32_t>(i_lineNumber % LINES_PER_CHECKPOINT)};
}

}  // namespace iv::logcat
