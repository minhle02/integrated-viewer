#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include "iv/base/Error.h"

namespace iv::platform {

// The kinds of the frames between the app and the helper of a remote ADB
// source. See docs/features/remote-adb/DESIGN.md.
enum TunnelKind : uint8_t {
  TUNNEL_KIND_NONE = 0,
  // From the app.
  TUNNEL_KIND_OPEN = 1,
  TUNNEL_KIND_WRITE = 2,
  TUNNEL_KIND_RECEIVE = 3,
  TUNNEL_KIND_CLOSE = 4,
  TUNNEL_KIND_HELLO = 5,  // the first request, of channel 0
  // From the helper.
  TUNNEL_KIND_OPENED = 11,
  TUNNEL_KIND_WRITTEN = 12,
  TUNNEL_KIND_DATA = 13,
  TUNNEL_KIND_FAILED = 14,
  TUNNEL_KIND_STATUS = 15,  // of channel 0: 1 byte, 1 for connected
  TUNNEL_KIND_MAX,
};

struct TunnelFrame {
  TunnelKind kind = TUNNEL_KIND_NONE;
  uint32_t channel = 0U;
  std::vector<std::byte> payload;  // after the channel
};

// Frames out of bytes that come in pieces. A frame is
// [u32 length, little-endian] [u8 kind] [u32 channel] [payload], where the
// length counts the channel and the payload.
class TunnelFrames {
 public:
  // The longest length of a frame that is read.
  static constexpr size_t MOST_LENGTH = size_t{1} << 20U;

  static std::vector<std::byte> encode(
      TunnelKind i_kind, uint32_t i_channel,
      std::span<const std::byte> i_payload = {});

  // A u32 as the payload of a frame, little-endian.
  static std::vector<std::byte> number(uint32_t i_value);

  void feed(std::span<const std::byte> i_bytes);
  // The next whole frame, or none yet. An error: the bytes are not frames, and
  // no more can be read.
  std::expected<std::optional<TunnelFrame>, base::Error> next();

 private:
  std::vector<std::byte> m_bytes;
  size_t m_taken = 0U;  // of m_bytes
};

}  // namespace iv::platform
