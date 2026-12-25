#include "iv/adb/ShellPacket.h"

#include <algorithm>
#include <string>
#include <utility>

namespace iv::adb {
namespace {

constexpr size_t HEADER_SIZE = 5U;
// A packet cannot be larger than this: a larger length is a broken stream.
constexpr uint32_t MAX_DATA = 1U << 20U;

}  // namespace

std::vector<std::byte> ShellPacket::encode(
    const ShellPacketId i_id, const std::span<const std::byte> i_data) {
  const auto size = static_cast<uint32_t>(i_data.size());
  // Sized once, then written: GCC 14 warns about push_back after reserve.
  std::vector<std::byte> out(HEADER_SIZE + i_data.size());
  out[0] = static_cast<std::byte>(i_id);
  for (size_t index = 0U; index < 4U; ++index) {
    out[1U + index] = static_cast<std::byte>((size >> (8U * index)) & 0xFFU);
  }
  std::ranges::copy(i_data, out.begin() + static_cast<ptrdiff_t>(HEADER_SIZE));
  return out;
}

std::vector<std::byte> ShellPacket::windowSize(const uint16_t i_cols,
                                               const uint16_t i_rows) {
  const std::string text =
      std::to_string(i_rows) + "x" + std::to_string(i_cols) + ",0x0";
  return encode(SHELL_PACKET_ID_WINDOW_SIZE, std::as_bytes(std::span(text)));
}

void ShellPacketReader::feed(const std::span<const std::byte> i_bytes) {
  if (m_taken > 0U) {
    m_pending.erase(m_pending.begin(),
                    m_pending.begin() + static_cast<std::ptrdiff_t>(m_taken));
    m_taken = 0U;
  }
  m_pending.insert(m_pending.end(), i_bytes.begin(), i_bytes.end());
}

std::optional<ShellPacketData> ShellPacketReader::next() {
  while (m_pending.size() - m_taken >= HEADER_SIZE) {
    const std::byte* const head = m_pending.data() + m_taken;
    uint32_t size = 0U;
    for (size_t index = 0U; index < 4U; ++index) {
      size |= static_cast<uint32_t>(head[1U + index]) << (8U * index);
    }
    if (size > MAX_DATA) {
      // Not a packet: drop what is left so that the reader cannot grow.
      m_pending.clear();
      m_taken = 0U;
      return std::nullopt;
    }
    if (m_pending.size() - m_taken < HEADER_SIZE + size) {
      return std::nullopt;
    }
    const auto id = static_cast<uint8_t>(head[0]);
    ShellPacketData packet;
    packet.data.assign(head + HEADER_SIZE, head + HEADER_SIZE + size);
    m_taken += HEADER_SIZE + size;
    if (id < SHELL_PACKET_ID_MAX) {
      packet.id = static_cast<ShellPacketId>(id);
      return packet;
    }
  }
  return std::nullopt;
}

}  // namespace iv::adb
