#pragma once

#include <cstddef>
#include <cstdint>
#include <span>
#include <string_view>
#include <vector>

namespace iv::logcat {

// Writes the cache's numbers and texts. Fixed-size numbers are little-endian.
class ByteWriter {
 public:
  explicit ByteWriter(std::vector<std::byte>& o_out) : m_out(o_out) {}

  void u8(const uint8_t i_value) { m_out.push_back(std::byte{i_value}); }

  void u32(const uint32_t i_value) { fixed(i_value, 4U); }

  void u64(const uint64_t i_value) { fixed(i_value, 8U); }

  // 7 bits a byte, the lowest first.
  void varint(uint64_t i_value) {
    while (i_value >= 0x80U) {
      m_out.push_back(static_cast<std::byte>((i_value & 0x7FU) | 0x80U));
      i_value >>= 7U;
    }
    m_out.push_back(static_cast<std::byte>(i_value));
  }

  // A signed number, small whether above or below 0.
  void signedVarint(const int64_t i_value) {
    varint((static_cast<uint64_t>(i_value) << 1U) ^
           static_cast<uint64_t>(i_value >> 63));
  }

  // Its length, then its bytes.
  void text(const std::string_view i_text) {
    varint(i_text.size());
    bytes(std::as_bytes(std::span(i_text)));
  }

  void bytes(const std::span<const std::byte> i_bytes) {
    m_out.insert(m_out.end(), i_bytes.begin(), i_bytes.end());
  }

 private:
  void fixed(const uint64_t i_value, const uint32_t i_size) {
    for (uint32_t index = 0U; index < i_size; ++index) {
      m_out.push_back(
          static_cast<std::byte>((i_value >> (8U * index)) & 0xFFU));
    }
  }

  std::vector<std::byte>& m_out;
};

// Reads what ByteWriter wrote. Reading past the end gives zeros and empty
// texts, and makes failed() true, so bytes that are not right cannot make it
// read outside them.
class ByteReader {
 public:
  explicit ByteReader(const std::span<const std::byte> i_in) : m_in(i_in) {}

  bool failed() const { return m_failed; }
  bool atEnd() const { return m_in.empty(); }
  size_t left() const { return m_in.size(); }

  uint8_t u8() { return static_cast<uint8_t>(fixed(1U)); }
  uint32_t u32() { return static_cast<uint32_t>(fixed(4U)); }
  uint64_t u64() { return fixed(8U); }

  uint64_t varint() {
    uint64_t value = 0U;
    for (uint32_t shift = 0U; shift < 64U; shift += 7U) {
      if (m_in.empty()) {
        m_failed = true;
        return 0U;
      }
      const auto byte = static_cast<uint64_t>(m_in.front());
      m_in = m_in.subspan(1U);
      value |= (byte & 0x7FU) << shift;
      if ((byte & 0x80U) == 0U) {
        return value;
      }
    }
    m_failed = true;
    return 0U;
  }

  // Passes i_count numbers written by varint, without reading their values:
  // each ends at the first byte with its high bit clear.
  void skipVarints(const size_t i_count) {
    size_t seen = 0U;
    size_t at = 0U;
    while (seen < i_count && at < m_in.size()) {
      if ((static_cast<uint8_t>(m_in[at]) & 0x80U) == 0U) {
        ++seen;
      }
      ++at;
    }
    m_in = m_in.subspan(at);
    if (seen < i_count) {
      m_failed = true;
    }
  }

  int64_t signedVarint() {
    const uint64_t value = varint();
    return static_cast<int64_t>(value >> 1U) ^
           -static_cast<int64_t>(value & 1U);
  }

  // A view into the bytes read.
  std::string_view text() {
    const std::span<const std::byte> part = bytes(varint());
    return {reinterpret_cast<const char*>(part.data()), part.size()};
  }

  std::span<const std::byte> bytes(const uint64_t i_count) {
    if (i_count > m_in.size()) {
      m_failed = true;
      m_in = {};
      return {};
    }
    const auto count = static_cast<size_t>(i_count);
    const std::span<const std::byte> part = m_in.first(count);
    m_in = m_in.subspan(count);
    return part;
  }

 private:
  uint64_t fixed(const uint32_t i_size) {
    const std::span<const std::byte> part = bytes(i_size);
    uint64_t value = 0U;
    for (size_t index = 0U; index < part.size(); ++index) {
      value |= static_cast<uint64_t>(part[index]) << (8U * index);
    }
    return value;
  }

  std::span<const std::byte> m_in;
  bool m_failed = false;
};

}  // namespace iv::logcat
