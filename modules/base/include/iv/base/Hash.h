#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <string_view>

namespace iv::base {

// FNV-1a of 64 bits: quick, and spread well enough to name things by. Not for
// anything an attacker chooses.
class Hash {
 public:
  void add(const std::span<const std::byte> i_bytes) {
    for (const std::byte byte : i_bytes) {
      m_value ^= static_cast<uint8_t>(byte);
      m_value *= PRIME;
    }
  }

  void add(const std::string_view i_text) {
    add(std::as_bytes(std::span(i_text.data(), i_text.size())));
  }

  // Its 8 bytes, lowest first, so that it hashes the same everywhere.
  void add(const uint64_t i_value) {
    std::array<std::byte, 8> bytes{};
    for (size_t index = 0U; index < bytes.size(); ++index) {
      bytes.at(index) =
          static_cast<std::byte>((i_value >> (8U * index)) & 0xFFU);
    }
    add(bytes);
  }

  uint64_t value() const { return m_value; }

  // 16 lowercase hex digits.
  std::string hex() const { return std::format("{:016x}", m_value); }

 private:
  static constexpr uint64_t PRIME = 1'099'511'628'211ULL;
  uint64_t m_value = 14'695'981'039'346'656'037ULL;
};

}  // namespace iv::base
