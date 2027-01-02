#include "iv/platform/TunnelFrames.h"

#include <flatbuffers/flatbuffers.h>

#include <format>

#include "tunnel_generated.h"

namespace iv::platform {
namespace {

namespace fb = iv::tunnel::fb;

constexpr size_t NUMBER_BYTES = 4U;

static_assert(static_cast<uint8_t>(fb::Body::Status) == TUNNEL_KIND_STATUS,
              "TunnelKind follows the union of the schema");
static_assert(static_cast<uint8_t>(fb::Body::MAX) + 1 == TUNNEL_KIND_MAX,
              "TunnelKind follows the union of the schema");

void append(std::vector<std::byte>& o_bytes, const uint32_t i_value) {
  for (uint32_t shift = 0U; shift < 32U; shift += 8U) {
    o_bytes.push_back(static_cast<std::byte>(i_value >> shift));
  }
}

uint32_t numberAt(const std::span<const std::byte> i_bytes) {
  uint32_t value = 0U;
  for (size_t index = 0U; index < NUMBER_BYTES && index < i_bytes.size();
       ++index) {
    value |= std::to_integer<uint32_t>(i_bytes[index]) << (8U * index);
  }
  return value;
}

// The bytes of a vector or of a string.
template <class Vector>
std::vector<std::byte> copied(const Vector* const i_vector) {
  if (i_vector == nullptr) {
    return {};
  }
  const auto bytes =
      std::as_bytes(std::span(i_vector->data(), i_vector->size()));
  return {bytes.begin(), bytes.end()};
}

// The table of the body, with the value of the payload.
flatbuffers::Offset<void> bodyOf(flatbuffers::FlatBufferBuilder& o_builder,
                                 const TunnelKind i_kind,
                                 const std::span<const std::byte> i_payload) {
  const auto* const data = reinterpret_cast<const uint8_t*>(i_payload.data());
  switch (i_kind) {
    case TUNNEL_KIND_HELLO:
      return fb::CreateHello(o_builder).Union();
    case TUNNEL_KIND_OPEN:
      return fb::CreateOpen(o_builder).Union();
    case TUNNEL_KIND_WRITE:
      return fb::CreateWrite(o_builder,
                             o_builder.CreateVector(data, i_payload.size()))
          .Union();
    case TUNNEL_KIND_RECEIVE:
      return fb::CreateReceive(o_builder, numberAt(i_payload)).Union();
    case TUNNEL_KIND_CLOSE:
      return fb::CreateClose(o_builder).Union();
    case TUNNEL_KIND_OPENED:
      return fb::CreateOpened(o_builder).Union();
    case TUNNEL_KIND_WRITTEN:
      return fb::CreateWritten(o_builder).Union();
    case TUNNEL_KIND_DATA:
      return fb::CreateData(o_builder,
                            o_builder.CreateVector(data, i_payload.size()))
          .Union();
    case TUNNEL_KIND_FAILED:
      return fb::CreateFailed(
                 o_builder,
                 o_builder.CreateString(reinterpret_cast<const char*>(data),
                                        i_payload.size()))
          .Union();
    case TUNNEL_KIND_STATUS:
      return fb::CreateStatus(o_builder, !i_payload.empty() &&
                                             i_payload.front() == std::byte{1})
          .Union();
    case TUNNEL_KIND_OPEN_SERVICE:
      return fb::CreateOpenService(
                 o_builder,
                 o_builder.CreateString(reinterpret_cast<const char*>(data),
                                        i_payload.size()))
          .Union();
    case TUNNEL_KIND_PAYLOAD:
      return fb::CreatePayload(o_builder,
                               o_builder.CreateVector(data, i_payload.size()))
          .Union();
    case TUNNEL_KIND_NONE:
    case TUNNEL_KIND_MAX:
      break;
  }
  return 0;
}

bool isOf(const TunnelKind i_kind, const TunnelSender i_from) {
  if (i_kind == TUNNEL_KIND_PAYLOAD) {
    return true;
  }
  const bool app =
      (i_kind >= TUNNEL_KIND_HELLO && i_kind <= TUNNEL_KIND_CLOSE) ||
      i_kind == TUNNEL_KIND_OPEN_SERVICE;
  return app == (i_from == TUNNEL_SENDER_APP);
}

// The message as a frame, if it is one that the sender sends.
std::optional<TunnelFrame> frameOf(const fb::Message& i_message,
                                   const TunnelSender i_from) {
  const auto kind =
      static_cast<TunnelKind>(static_cast<uint8_t>(i_message.body_type()));
  const bool known = kind > TUNNEL_KIND_NONE && kind < TUNNEL_KIND_MAX;
  if (!known || !isOf(kind, i_from)) {
    return std::nullopt;
  }
  TunnelFrame frame{
      .kind = kind, .channel = i_message.channel(), .payload = {}};
  if (const auto* const write = i_message.body_as_Write()) {
    frame.payload = copied(write->data());
  } else if (const auto* const receive = i_message.body_as_Receive()) {
    frame.payload = TunnelFrames::number(receive->most());
  } else if (const auto* const data = i_message.body_as_Data()) {
    frame.payload = copied(data->data());
  } else if (const auto* const failed = i_message.body_as_Failed()) {
    frame.payload = copied(failed->reason());
  } else if (const auto* const status = i_message.body_as_Status()) {
    frame.payload = {std::byte{status->connected()}};
  } else if (const auto* const service = i_message.body_as_OpenService()) {
    frame.payload = copied(service->service());
  } else if (const auto* const payload = i_message.body_as_Payload()) {
    frame.payload = copied(payload->data());
  }
  return frame;
}

}  // namespace

std::vector<std::byte> TunnelFrames::encode(
    const TunnelKind i_kind, const uint32_t i_channel,
    const std::span<const std::byte> i_payload) {
  flatbuffers::FlatBufferBuilder builder;
  const flatbuffers::Offset<void> body = bodyOf(builder, i_kind, i_payload);
  fb::FinishMessageBuffer(
      builder, fb::CreateMessage(builder, i_channel,
                                 static_cast<fb::Body>(i_kind), body));
  const auto message =
      std::as_bytes(std::span(builder.GetBufferPointer(), builder.GetSize()));
  std::vector<std::byte> bytes;
  bytes.reserve(NUMBER_BYTES + message.size());
  append(bytes, static_cast<uint32_t>(message.size()));
  bytes.insert(bytes.end(), message.begin(), message.end());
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
  while (true) {
    const std::span<const std::byte> rest =
        std::span<const std::byte>(m_bytes).subspan(m_taken);
    if (rest.size() < NUMBER_BYTES) {
      return std::nullopt;
    }
    const size_t length = numberAt(rest);
    const auto bad = [length] {
      return std::unexpected(base::Error{
          base::ERROR_CODE_IO,
          std::format("the helper sent a bad frame, of length {}", length)});
    };
    if (length > MOST_LENGTH) {
      return bad();
    }
    if (rest.size() < NUMBER_BYTES + length) {
      return std::nullopt;
    }
    // A copy of its own, which starts where a message may be read.
    const std::span<const std::byte> body = rest.subspan(NUMBER_BYTES, length);
    const std::vector<std::byte> message(body.begin(), body.end());
    const auto* const data = reinterpret_cast<const uint8_t*>(message.data());
    flatbuffers::Verifier verifier(data, message.size());
    if (!fb::VerifyMessageBuffer(verifier)) {
      return bad();
    }
    m_taken += NUMBER_BYTES + length;
    if (auto frame = frameOf(*fb::GetMessage(data), m_from)) {
      return frame;
    }
  }
}

}  // namespace iv::platform
