#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <expected>
#include <limits>
#include <span>
#include <string>
#include <utility>

#include "iv/ports/ByteSource.h"

namespace iv::logcat {

// A ByteSource over a string, for tests. It can return short reads, can fail
// from a given offset on, and can count its reads.
class MemoryByteSource final : public ports::ByteSource {
 public:
  explicit MemoryByteSource(std::string i_content)
      : m_content(std::move(i_content)) {}

  void limitReads(const size_t i_maxBytes) { m_maxBytes = i_maxBytes; }
  void failFrom(const uint64_t i_offset) { m_failOffset = i_offset; }
  void truncate(const size_t i_size) { m_content.resize(i_size); }
  // Adds one to the counter at each read, which must outlive the source.
  void countReadsIn(std::atomic<uint64_t>* const o_counter) {
    m_readCounter = o_counter;
  }

  uint64_t size() const override { return m_content.size(); }

  std::expected<size_t, base::Error> read(
      const uint64_t i_offset, const std::span<std::byte> o_buffer) override {
    if (m_readCounter != nullptr) {
      ++*m_readCounter;
    }
    if (i_offset >= m_failOffset) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO, "injected failure"});
    }
    if (i_offset >= m_content.size()) {
      return 0U;
    }
    const size_t offset = static_cast<size_t>(i_offset);
    const size_t count =
        std::min({m_maxBytes, o_buffer.size(), m_content.size() - offset});
    const auto bytes = std::as_bytes(std::span(m_content));
    std::ranges::copy(bytes.subspan(offset, count), o_buffer.begin());
    return count;
  }

 private:
  std::string m_content;
  size_t m_maxBytes = std::numeric_limits<size_t>::max();
  uint64_t m_failOffset = std::numeric_limits<uint64_t>::max();
  std::atomic<uint64_t>* m_readCounter = nullptr;
};

}  // namespace iv::logcat
