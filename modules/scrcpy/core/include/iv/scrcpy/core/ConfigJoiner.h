#pragma once

#include <optional>
#include <vector>

#include "iv/scrcpy/core/PacketReader.h"

namespace iv::scrcpy {

// A decoder needs the settings of the video (the SPS and PPS, in the config
// packet) in front of the key frame that they are for. This keeps a config
// packet, and puts it in front of the next packet.
class ConfigJoiner {
 public:
  // A config packet gives nothing yet. Any other packet comes back, with the
  // config packet before it if one was kept.
  std::optional<Packet> join(Packet i_packet);

 private:
  std::vector<std::byte> m_config;
};

}  // namespace iv::scrcpy
