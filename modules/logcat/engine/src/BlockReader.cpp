#include "BlockReader.h"

#include <algorithm>
#include <cassert>
#include <iterator>
#include <ranges>
#include <string_view>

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

BlockReader::BlockReader(ports::ByteSource& i_source, const size_t i_blockSize,
                         const uint64_t i_offset, const bool i_splitDates)
    : m_source(i_source),
      m_blockSize(i_blockSize),
      m_splitDates(i_splitDates),
      m_offset(i_offset) {
  assert(i_blockSize > 0U);
}

size_t BlockReader::dateEnd(const std::span<const std::byte> i_bytes) {
  const std::string_view text(reinterpret_cast<const char*>(i_bytes.data()),
                              i_bytes.size());
  std::string_view date;
  size_t start = 0U;
  while (start < text.size()) {
    // A logcat line starts with its date: digits and '-', 5 or 10 of them.
    // Another line that looks so ends a block too, which does no harm.
    const size_t end = text.find_first_not_of("0123456789-", start);
    const size_t length =
        (end == std::string_view::npos ? text.size() : end) - start;
    if (length == 5U || length == 10U) {
      const std::string_view found = text.substr(start, length);
      if (date.empty()) {
        date = found;
      } else if (found != date) {
        return start;
      }
    }
    const size_t newline = text.find('\n', start);
    if (newline == std::string_view::npos) {
      break;
    }
    start = newline + 1U;
  }
  return text.size();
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
    size_t blockSize = filled < o_buffer.size() ? filled : wholeLinesSize(data);
    if (blockSize > 0U) {
      if (m_splitDates) {
        blockSize = dateEnd(data.first(blockSize));
      }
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
