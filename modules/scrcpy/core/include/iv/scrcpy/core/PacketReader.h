#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <vector>

#include "iv/base/Error.h"

namespace iv::scrcpy {

// One packet of video, as the server sends it.
struct Packet {
  std::vector<std::byte> bytes;
  uint64_t pts = 0U;  // microseconds
  bool isConfig = false;
  bool isKeyFrame = false;
};

// Cuts the video channel into packets: a header of 12 bytes (64 bits of PTS and
// flags, 32 bits of size, big-endian), then the payload. Bit 63 of the first
// number is "config", bit 62 is "key frame". It does no I/O.
class PacketReader {
 public:
  // The largest payload that is believed. A larger size means that the channel
  // is not in step.
  static constexpr uint32_t LARGEST_PACKET = uint32_t{64} << 20U;

  /**
   * @brief Takes what arrived.
   *
   * @return The packets that these bytes completed, which may be none. An error
   *         means that the data is not understood, and nothing more should be
   *         fed.
   */
  std::expected<std::vector<Packet>, base::Error> feed(
      const std::span<const std::byte> i_bytes);

 private:
  static constexpr size_t HEADER_SIZE = 12U;

  std::vector<std::byte> m_pending;  // not yet a whole packet
};

}  // namespace iv::scrcpy
