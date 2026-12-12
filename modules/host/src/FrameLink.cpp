#include "iv/host/FrameLink.h"

#include <vector>

#include "iv/base/Log.h"

namespace iv::host {

FrameLink::FrameLink(FrameWriter& i_writer, const FrameKind i_kind)
    : m_writer(i_writer), m_kind(i_kind) {}

void FrameLink::send(const std::span<const std::byte> i_message) {
  if (!m_writer.send(
          m_kind, std::vector<std::byte>(i_message.begin(), i_message.end()))) {
    IV_LOG_WARNING("a message of {} bytes was not sent", i_message.size());
  }
}

}  // namespace iv::host
