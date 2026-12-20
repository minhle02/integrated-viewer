#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <span>
#include <variant>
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

// The size of the pictures from here on. The server sends one first, and one
// more each time that it makes a new capture, such as after a rotation.
struct Session {
  uint32_t width = 0U;
  uint32_t height = 0U;

  bool operator==(const Session&) const = default;
};

// What the video channel holds, after its intro: a session packet or a packet
// of video.
using Unit = std::variant<Session, Packet>;

// Cuts the video channel into units of the scrcpy 4.1 format. Each starts with
// a header of 12 bytes, big-endian. If bit 63 of the first 64 bits is set, it
// is a session packet: bytes 4 to 7 are the width and bytes 8 to 11 the height,
// and no payload follows. Else it is a packet of video: the first 64 bits are
// the PTS and the flags (bit 62 "config", bit 61 "key frame"), the next 32 bits
// the size of the payload that follows, which is not 0. It does no I/O.
class PacketReader {
 public:
  // The largest payload that is believed. A larger size means that the channel
  // is not in step.
  static constexpr uint32_t LARGEST_PACKET = uint32_t{64} << 20U;

  /**
   * @brief Takes what arrived.
   *
   * @return The units that these bytes completed, which may be none. An error
   *         means that the data is not understood, and nothing more should be
   *         fed.
   */
  std::expected<std::vector<Unit>, base::Error> feed(
      const std::span<const std::byte> i_bytes);

 private:
  static constexpr size_t HEADER_SIZE = 12U;

  std::vector<std::byte> m_pending;  // not yet a whole unit
};

}  // namespace iv::scrcpy
