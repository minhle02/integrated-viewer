#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace iv::scrcpy {

// The command that starts the scrcpy server on a device, and the names it
// uses. The version is pinned: the server refuses another one.
class ServerArgs {
 public:
  // Where the server file goes on the device.
  static constexpr std::string_view REMOTE_PATH =
      "/data/local/tmp/iv-scrcpy-server.jar";
  static constexpr std::string_view VERSION = "3.1";

  // The name of the server's socket, which the scid keeps apart from the
  // servers of other mirrors.
  static std::string socketName(const uint32_t i_scid);

  // Mirrors the screen: one video channel of H.264 and one control channel.
  // i_maxSize 0 keeps the size of the screen.
  static std::string mirror(const uint32_t i_scid, const uint32_t i_displayId,
                            const uint32_t i_maxSize);

  // Prints the displays of the device and ends.
  static std::string listDisplays(const uint32_t i_scid);
};

}  // namespace iv::scrcpy
