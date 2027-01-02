#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include "iv/base/Error.h"

namespace iv::platform {

// The messages between the app and the helper of a remote ADB source or of a
// mirror source: the members of the union of schema/tunnel.fbs, in its order.
enum TunnelKind : uint8_t {
  TUNNEL_KIND_NONE = 0,
  // From the app.
  TUNNEL_KIND_HELLO,  // the first one, of channel 0
  TUNNEL_KIND_OPEN,
  TUNNEL_KIND_WRITE,
  TUNNEL_KIND_RECEIVE,
  TUNNEL_KIND_CLOSE,
  // From the helper.
  TUNNEL_KIND_OPENED,
  TUNNEL_KIND_WRITTEN,
  TUNNEL_KIND_DATA,
  TUNNEL_KIND_FAILED,
  TUNNEL_KIND_STATUS,  // of channel 0
  // Of a mirror, from the app.
  TUNNEL_KIND_LIST_DISPLAYS,
  TUNNEL_KIND_OPEN_MIRROR,
  TUNNEL_KIND_MIRROR_INPUT,
  TUNNEL_KIND_REQUEST_KEY_FRAME,
  // Of a mirror, from the helper.
  TUNNEL_KIND_DISPLAYS,
  TUNNEL_KIND_MIRROR_STARTED,
  TUNNEL_KIND_MIRROR_SIZED,
  TUNNEL_KIND_MIRROR_PACKET,
  TUNNEL_KIND_LINK,  // of channel 0
  TUNNEL_KIND_MAX,
};

// Who sent the messages that are read.
enum TunnelSender : uint8_t {
  TUNNEL_SENDER_APP = 0,
  TUNNEL_SENDER_HELPER,
  TUNNEL_SENDER_MAX,
};

struct TunnelFrame {
  TunnelKind kind = TUNNEL_KIND_NONE;
  uint32_t channel = 0U;
  // The one value of the message: the bytes of WRITE and DATA, the text of
  // FAILED, the number of RECEIVE (see number), one byte of STATUS. Empty for
  // the messages of a mirror.
  std::vector<std::byte> payload;
  // The whole Message, for who reads the messages of a mirror.
  std::vector<std::byte> message;
};

// Messages as bytes, and out of bytes that come in pieces. A frame is
// [u32 length, little-endian] [a Message of schema/tunnel.fbs].
class TunnelFrames {
 public:
  // The longest length of a frame that is read.
  static constexpr size_t MOST_LENGTH = size_t{1} << 20U;

  explicit TunnelFrames(TunnelSender i_from = TUNNEL_SENDER_HELPER)
      : m_from(i_from) {}

  // i_payload as in TunnelFrame. Not for the messages of a mirror.
  static std::vector<std::byte> encode(
      TunnelKind i_kind, uint32_t i_channel,
      std::span<const std::byte> i_payload = {});

  // A frame of a whole Message of the schema, with this channel in place of
  // its own. Empty if the bytes are no such Message, or have no channel.
  static std::vector<std::byte> wrap(std::vector<std::byte> i_message,
                                     uint32_t i_channel);

  // A u32 as the payload of a frame, little-endian.
  static std::vector<std::byte> number(uint32_t i_value);

  void feed(std::span<const std::byte> i_bytes);
  // The next whole message, or none yet. A message that the sender does not
  // send, such as a newer one, is passed over. An error: the bytes are not
  // frames, and no more can be read.
  std::expected<std::optional<TunnelFrame>, base::Error> next();

 private:
  TunnelSender m_from;
  std::vector<std::byte> m_bytes;
  size_t m_taken = 0U;  // of m_bytes
};

}  // namespace iv::platform
