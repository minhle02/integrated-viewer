#include "iv/logcat/engine/BlockReader.h"

#include <algorithm>
#include <cassert>
#include <iterator>
#include <ranges>

namespace iv::logcat {
namespace {

constexpr size_t DEFAULT_BLOCK_SIZE = size_t{4} << 20U;
constexpr std::byte NEWLINE{'\n'};

// The length of i_bytes up to and including its last newline, or 0 if none.
size_t wholeLinesSize(const std::span<const std::byte> i_bytes) {
  const auto backwards = std::views::reverse(i_bytes);
  const auto found = std::ranges::find(backwards, NEWLINE);
  return static_cast<size_t>(std::distance(found, backwards.end()));
}

}  // namespace

BlockReader::BlockReader(ports::ByteSource& i_source)
    : BlockReader(i_source, DEFAULT_BLOCK_SIZE) {}

BlockReader::BlockReader(ports::ByteSource& i_source, const size_t i_blockSize)
    : m_source(i_source), m_blockSize(i_blockSize), m_buffer(i_blockSize) {
  assert(i_blockSize > 0U);
}

std::expected<std::optional<Block>, base::Error> BlockReader::next() {
  // Drop what was handed out and move the unfinished line to the front.
  std::copy(m_buffer.begin() + static_cast<std::ptrdiff_t>(m_returned),
            m_buffer.begin() + static_cast<std::ptrdiff_t>(m_filled),
            m_buffer.begin());
  m_filled -= m_returned;
  m_offset += m_returned;
  m_returned = 0U;
  // A very long line may have grown the buffer.
  if (m_buffer.size() > m_blockSize && m_filled < m_blockSize) {
    m_buffer.resize(m_blockSize);
  }

  while (true) {
    const auto filled = fill();
    if (!filled) {
      return std::unexpected(filled.error());
    }
    if (m_filled == 0U) {
      return std::nullopt;
    }

    const auto data = std::span<const std::byte>(m_buffer).first(m_filled);
    // A buffer that is not full means the source has ended.
    m_returned = m_filled < m_buffer.size() ? m_filled : wholeLinesSize(data);
    if (m_returned > 0U) {
      return Block{m_offset, data.first(m_returned)};
    }
    // One line fills the whole buffer.
    m_buffer.resize(m_buffer.size() * 2U);
  }
}

std::expected<void, base::Error> BlockReader::fill() {
  while (m_filled < m_buffer.size()) {
    const auto readCount = m_source.read(m_offset + m_filled,
                                         std::span(m_buffer).subspan(m_filled));
    if (!readCount) {
      return std::unexpected(readCount.error());
    }
    if (*readCount == 0U) {
      break;
    }
    m_filled += *readCount;
  }
  return {};
}

}  // namespace iv::logcat
