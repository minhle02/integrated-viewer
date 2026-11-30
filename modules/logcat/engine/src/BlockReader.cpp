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
    : m_source(i_source), m_blockSize(i_blockSize) {
  assert(i_blockSize > 0U);
}

std::expected<std::optional<Block>, base::Error> BlockReader::next(
    std::vector<std::byte>& o_buffer) {
  // Start with the unfinished line, leaving room to read more.
  o_buffer.resize(std::max(m_blockSize, m_carry.size() + 1U));
  std::ranges::copy(m_carry, o_buffer.begin());
  size_t filled = m_carry.size();

  while (true) {
    const auto readCount =
        fill(m_offset + filled, std::span(o_buffer).subspan(filled));
    if (!readCount) {
      return std::unexpected(readCount.error());
    }
    filled += *readCount;
    if (filled == 0U) {
      return std::nullopt;
    }

    const auto data = std::span<const std::byte>(o_buffer).first(filled);
    // A buffer that is not full means the source has ended.
    const size_t blockSize =
        filled < o_buffer.size() ? filled : wholeLinesSize(data);
    if (blockSize > 0U) {
      const auto rest = data.subspan(blockSize);
      m_carry.assign(rest.begin(), rest.end());
      const Block block{m_offset, data.first(blockSize)};
      m_offset += blockSize;
      return block;
    }
    // One line fills the whole buffer.
    o_buffer.resize(o_buffer.size() * 2U);
  }
}

std::expected<size_t, base::Error> BlockReader::fill(
    const uint64_t i_offset, const std::span<std::byte> o_space) {
  size_t filled = 0U;
  while (filled < o_space.size()) {
    const auto readCount =
        m_source.read(i_offset + filled, o_space.subspan(filled));
    if (!readCount) {
      return std::unexpected(readCount.error());
    }
    if (*readCount == 0U) {
      break;
    }
    filled += *readCount;
  }
  return filled;
}

}  // namespace iv::logcat
