#include "iv/scrcpy/core/PacketReader.h"

#include <algorithm>

namespace iv::scrcpy {
namespace {

constexpr uint64_t CONFIG_FLAG = uint64_t{1} << 63U;
constexpr uint64_t KEY_FRAME_FLAG = uint64_t{1} << 62U;

uint64_t bigEndian(const std::span<const std::byte> i_bytes) {
  uint64_t value = 0U;
  for (const std::byte byte : i_bytes) {
    value = (value << 8U) | static_cast<uint64_t>(byte);
  }
  return value;
}

}  // namespace

std::expected<std::vector<Packet>, base::Error> PacketReader::feed(
    const std::span<const std::byte> i_bytes) {
  m_pending.insert(m_pending.end(), i_bytes.begin(), i_bytes.end());
  std::vector<Packet> packets;
  size_t at = 0U;
  while (m_pending.size() - at >= HEADER_SIZE) {
    const std::span<const std::byte> header =
        std::span(m_pending).subspan(at, HEADER_SIZE);
    const uint64_t flags = bigEndian(header.first(8U));
    const auto size = static_cast<uint32_t>(bigEndian(header.subspan(8U)));
    if (size > LARGEST_PACKET) {
      return std::unexpected(base::Error{
          base::ERROR_CODE_IO, "the video has a packet that is too large"});
    }
    if (m_pending.size() - at - HEADER_SIZE < size) {
      break;
    }
    Packet packet;
    packet.isConfig = (flags & CONFIG_FLAG) != 0U;
    packet.isKeyFrame = (flags & KEY_FRAME_FLAG) != 0U;
    packet.pts = flags & ~(CONFIG_FLAG | KEY_FRAME_FLAG);
    const auto payload =
        m_pending.begin() + static_cast<std::ptrdiff_t>(at + HEADER_SIZE);
    packet.bytes.assign(payload, payload + static_cast<std::ptrdiff_t>(size));
    packets.push_back(std::move(packet));
    at += HEADER_SIZE + size;
  }
  m_pending.erase(m_pending.begin(),
                  m_pending.begin() + static_cast<std::ptrdiff_t>(at));
  return packets;
}

}  // namespace iv::scrcpy
