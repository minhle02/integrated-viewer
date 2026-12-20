#include "iv/scrcpy/core/ConfigJoiner.h"

#include <utility>

namespace iv::scrcpy {

std::optional<Packet> ConfigJoiner::join(Packet i_packet) {
  if (i_packet.isConfig) {
    m_config = std::move(i_packet.bytes);
    return std::nullopt;
  }
  if (!m_config.empty()) {
    m_config.insert(m_config.end(), i_packet.bytes.begin(),
                    i_packet.bytes.end());
    i_packet.bytes = std::exchange(m_config, {});
  }
  return i_packet;
}

}  // namespace iv::scrcpy
