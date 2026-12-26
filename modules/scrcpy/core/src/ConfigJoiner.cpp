#include "iv/scrcpy/core/ConfigJoiner.h"

#include <algorithm>
#include <cstddef>
#include <utility>

namespace iv::scrcpy {

std::optional<Packet> ConfigJoiner::join(Packet i_packet) {
  if (i_packet.isConfig) {
    m_config = std::move(i_packet.bytes);
    return std::nullopt;
  }
  if (!m_config.empty()) {
    // Sized once, then written: GCC 14 warns about vector::insert here.
    const size_t configSize = m_config.size();
    m_config.resize(configSize + i_packet.bytes.size());
    std::ranges::copy(i_packet.bytes,
                      m_config.begin() + static_cast<ptrdiff_t>(configSize));
    i_packet.bytes = std::exchange(m_config, {});
  }
  return i_packet;
}

}  // namespace iv::scrcpy
