#pragma once

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <span>
#include <string_view>
#include <utility>
#include <vector>

namespace iv::base {

// Bytes of a known size, such as a file, that a reader takes in pieces. read
// is safe on any thread, and at the same time on two.
class ByteSource {
 public:
  ByteSource() = default;
  ByteSource(const ByteSource&) = delete;
  ByteSource& operator=(const ByteSource&) = delete;
  virtual ~ByteSource() = default;

  virtual uint64_t size() const = 0;
  // Copies the bytes from i_offset into o_buffer, as many as fit. Gives the
  // count: fewer than asked at the end, and 0 when the bytes can no longer be
  // read.
  virtual size_t read(uint64_t i_offset,
                      std::span<std::byte> o_buffer) const = 0;
};

// Bytes in memory that it does not own.
class SpanSource final : public ByteSource {
 public:
  explicit SpanSource(const std::span<const std::byte> i_bytes)
      : m_bytes(i_bytes) {}

  uint64_t size() const override { return m_bytes.size(); }

  size_t read(const uint64_t i_offset,
              const std::span<std::byte> o_buffer) const override {
    if (i_offset >= m_bytes.size()) {
      return 0U;
    }
    const size_t count = std::min(
        o_buffer.size(), m_bytes.size() - static_cast<size_t>(i_offset));
    std::memcpy(o_buffer.data(), m_bytes.data() + i_offset, count);
    return count;
  }

 private:
  std::span<const std::byte> m_bytes;
};

// Bytes in memory that it owns.
class MemorySource final : public ByteSource {
 public:
  explicit MemorySource(std::vector<std::byte> i_bytes)
      : m_bytes(std::move(i_bytes)), m_view(m_bytes) {}
  static std::shared_ptr<MemorySource> ofText(const std::string_view i_text) {
    const auto* const first = reinterpret_cast<const std::byte*>(i_text.data());
    return std::make_shared<MemorySource>(
        std::vector<std::byte>(first, first + i_text.size()));
  }

  uint64_t size() const override { return m_view.size(); }
  size_t read(const uint64_t i_offset,
              const std::span<std::byte> o_buffer) const override {
    return m_view.read(i_offset, o_buffer);
  }

 private:
  std::vector<std::byte> m_bytes;
  SpanSource m_view;
};

}  // namespace iv::base
