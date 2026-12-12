#include "iv/host/FrameReader.h"

#include <algorithm>
#include <string>
#include <utility>

namespace iv::host {
namespace {

// What is set aside for a payload before its bytes have come: a length that is
// garbage then costs this much, not what it says.
constexpr uint32_t FIRST_RESERVE = 64U * 1024U;

uint32_t littleEndian(const std::span<const std::byte, 4> i_bytes) {
  uint32_t value = 0U;
  for (size_t index = 0U; index < i_bytes.size(); ++index) {
    value |= static_cast<uint32_t>(i_bytes[index]) << (8U * index);
  }
  return value;
}

}  // namespace

FrameReader::FrameReader(const uint32_t i_maxPayload)
    : m_maxPayload(i_maxPayload) {}

std::expected<void, base::Error> FrameReader::feed(
    std::span<const std::byte> i_bytes) {
  if (m_failed) {
    return std::unexpected(*m_failed);
  }
  while (!i_bytes.empty()) {
    if (!m_inPayload) {
      const size_t take =
          std::min(FRAME_HEADER_BYTES - m_headerHave, i_bytes.size());
      std::copy_n(i_bytes.begin(), take,
                  m_header.begin() + static_cast<ptrdiff_t>(m_headerHave));
      m_headerHave += take;
      i_bytes = i_bytes.subspan(take);
      if (m_headerHave < FRAME_HEADER_BYTES) {
        break;
      }
      m_headerHave = 0U;
      m_wanted =
          littleEndian(std::span<const std::byte, 4>(m_header.data(), 4));
      m_kind = static_cast<uint8_t>(m_header[4]);
      if (m_wanted > m_maxPayload) {
        m_failed = base::Error{base::ERROR_CODE_INVALID_ARGUMENT,
                               "a frame of " + std::to_string(m_wanted) +
                                   " bytes is more than " +
                                   std::to_string(m_maxPayload)};
        return std::unexpected(*m_failed);
      }
      m_inPayload = true;
      m_payload.clear();
      m_payload.reserve(std::min(m_wanted, FIRST_RESERVE));
      if (m_wanted == 0U) {  // whole already, though no byte may follow
        m_done.push_back(Frame{m_kind, {}});
        m_inPayload = false;
        continue;
      }
    }
    const size_t take =
        std::min<size_t>(m_wanted - m_payload.size(), i_bytes.size());
    const auto part = i_bytes.first(take);
    m_payload.insert(m_payload.end(), part.begin(), part.end());
    i_bytes = i_bytes.subspan(take);
    if (m_payload.size() == m_wanted) {
      m_done.push_back(Frame{m_kind, std::move(m_payload)});
      m_payload = {};
      m_inPayload = false;
    }
  }
  return {};
}

bool FrameReader::midFrame() const { return m_headerHave > 0U || m_inPayload; }

std::optional<Frame> FrameReader::next() {
  if (m_done.empty()) {
    return std::nullopt;
  }
  Frame frame = std::move(m_done.front());
  m_done.pop_front();
  return frame;
}

}  // namespace iv::host
