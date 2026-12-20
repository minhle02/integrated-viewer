#include "iv/scrcpy/core/PacketReader.h"

#include <algorithm>

namespace iv::scrcpy {
namespace {

constexpr uint64_t SESSION_FLAG = uint64_t{1} << 63U;
constexpr uint64_t CONFIG_FLAG = uint64_t{1} << 62U;
constexpr uint64_t KEY_FRAME_FLAG = uint64_t{1} << 61U;

uint64_t bigEndian(const std::span<const std::byte> i_bytes) {
  uint64_t value = 0U;
  for (const std::byte byte : i_bytes) {
    value = (value << 8U) | static_cast<uint64_t>(byte);
  }
  return value;
}

}  // namespace

std::expected<std::vector<Unit>, base::Error> PacketReader::feed(
    const std::span<const std::byte> i_bytes) {
  m_pending.insert(m_pending.end(), i_bytes.begin(), i_bytes.end());
  std::vector<Unit> units;
  size_t at = 0U;
  while (m_pending.size() - at >= HEADER_SIZE) {
    const std::span<const std::byte> header =
        std::span(m_pending).subspan(at, HEADER_SIZE);
    const uint64_t flags = bigEndian(header.first(8U));
    if ((flags & SESSION_FLAG) != 0U) {
      // Bit 0 of byte 3 says that the client resized the window: not used.
      units.emplace_back(
          Session{static_cast<uint32_t>(bigEndian(header.subspan(4U, 4U))),
                  static_cast<uint32_t>(bigEndian(header.subspan(8U, 4U)))});
      at += HEADER_SIZE;
      continue;
    }
    const auto size = static_cast<uint32_t>(bigEndian(header.subspan(8U)));
    if (size == 0U || size > LARGEST_PACKET) {
      return std::unexpected(
          base::Error{base::ERROR_CODE_IO,
                      "the video has a packet of a size that cannot be"});
    }
    if (m_pending.size() - at - HEADER_SIZE < size) {
      break;
    }
    Packet packet;
    packet.isConfig = (flags & CONFIG_FLAG) != 0U;
    packet.isKeyFrame = (flags & KEY_FRAME_FLAG) != 0U;
    packet.pts = flags & ~(SESSION_FLAG | CONFIG_FLAG | KEY_FRAME_FLAG);
    const auto payload =
        m_pending.begin() + static_cast<std::ptrdiff_t>(at + HEADER_SIZE);
    packet.bytes.assign(payload, payload + static_cast<std::ptrdiff_t>(size));
    units.emplace_back(std::move(packet));
    at += HEADER_SIZE + size;
  }
  m_pending.erase(m_pending.begin(),
                  m_pending.begin() + static_cast<std::ptrdiff_t>(at));
  return units;
}

}  // namespace iv::scrcpy
