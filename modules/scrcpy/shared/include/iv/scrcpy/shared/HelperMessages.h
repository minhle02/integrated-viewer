#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

#include "iv/scrcpy/core/ControlMessage.h"
#include "iv/scrcpy/core/DisplayList.h"

namespace iv::scrcpy {

// What the helper of a mirror source sends on the channel of a mirror or of a
// list of displays.

struct HelperDisplays {
  std::vector<Display> displays;  // as the helper orders them
};

struct HelperStarted {
  std::string deviceName;
  uint32_t width = 0U;
  uint32_t height = 0U;
};

struct HelperSized {
  uint32_t width = 0U;
  uint32_t height = 0U;
};

struct HelperPacket {
  std::vector<std::byte> bytes;
  bool isKeyFrame = false;
  uint64_t pts = 0U;
};

struct HelperFailed {
  std::string reason;
};

using HelperMessage = std::variant<HelperDisplays, HelperStarted, HelperSized,
                                   HelperPacket, HelperFailed>;

// The messages between the app and the helper of a mirror source: each is one
// Message of modules/platform/schema/tunnel.fbs, for a channel to
// ports::MirrorHelper, which writes the number of the channel.
class HelperMessages {
 public:
  static std::vector<std::byte> listDisplays(std::string_view i_serial);
  static std::vector<std::byte> openMirror(std::string_view i_serial,
                                           uint32_t i_displayId);
  static std::vector<std::byte> input(const ControlMessage& i_message);
  static std::vector<std::byte> requestKeyFrame();

  // Nothing for a message that is not one of HelperMessage.
  static std::optional<HelperMessage> read(
      std::span<const std::byte> i_message);
};

}  // namespace iv::scrcpy
