#include "iv/platform/TunnelFrames.h"

#include <format>

namespace iv::platform {
namespace {

constexpr size_t LENGTH_BYTES = 4U;
constexpr size_t KIND_BYTES = 1U;
constexpr size_t CHANNEL_BYTES = 4U;
constexpr size_t HEAD_BYTES = LENGTH_BYTES + KIND_BYTES;

void append(std::vector<std::byte>& o_bytes, const uint32_t i_value) {
  for (uint32_t shift = 0U; shift < 32U; shift += 8U) {
    o_bytes.push_back(static_cast<std::byte>(i_value >> shift));
  }
}

uint32_t numberAt(const std::span<const std::byte> i_bytes) {
  uint32_t value = 0U;
  for (size_t index = 0U; index < LENGTH_BYTES; ++index) {
    value |= std::to_integer<uint32_t>(i_bytes[index]) << (8U * index);
  }
  return value;
}

}  // namespace

std::vector<std::byte> TunnelFrames::encode(
    const TunnelKind i_kind, const uint32_t i_channel,
    const std::span<const std::byte> i_payload) {
  std::vector<std::byte> bytes;
  bytes.reserve(HEAD_BYTES + CHANNEL_BYTES + i_payload.size());
  append(bytes, static_cast<uint32_t>(CHANNEL_BYTES + i_payload.size()));
  bytes.push_back(static_cast<std::byte>(i_kind));
  append(bytes, i_channel);
  bytes.insert(bytes.end(), i_payload.begin(), i_payload.end());
  return bytes;
}

std::vector<std::byte> TunnelFrames::number(const uint32_t i_value) {
  std::vector<std::byte> bytes;
  append(bytes, i_value);
  return bytes;
}

void TunnelFrames::feed(const std::span<const std::byte> i_bytes) {
  m_bytes.erase(m_bytes.begin(),
                m_bytes.begin() + static_cast<std::ptrdiff_t>(m_taken));
  m_taken = 0U;
  m_bytes.insert(m_bytes.end(), i_bytes.begin(), i_bytes.end());
}

std::expected<std::optional<TunnelFrame>, base::Error> TunnelFrames::next() {
  const std::span<const std::byte> rest =
      std::span<const std::byte>(m_bytes).subspan(m_taken);
  if (rest.size() < HEAD_BYTES) {
    return std::nullopt;
  }
  const size_t length = numberAt(rest);
  const auto kind = std::to_integer<uint8_t>(rest[LENGTH_BYTES]);
  // Only the helper's frames are read.
  if (length < CHANNEL_BYTES || length > MOST_LENGTH ||
      kind < TUNNEL_KIND_OPENED || kind >= TUNNEL_KIND_MAX) {
    return std::unexpected(base::Error{
        base::ERROR_CODE_IO,
        std::format("the helper sent a bad frame, of kind {} and length {}",
                    kind, length)});
  }
  if (rest.size() < HEAD_BYTES + length) {
    return std::nullopt;
  }
  const std::span<const std::byte> body = rest.subspan(HEAD_BYTES, length);
  TunnelFrame frame;
  frame.kind = static_cast<TunnelKind>(kind);
  frame.channel = numberAt(body);
  frame.payload.assign(body.begin() + CHANNEL_BYTES, body.end());
  m_taken += HEAD_BYTES + length;
  return frame;
}

}  // namespace iv::platform
