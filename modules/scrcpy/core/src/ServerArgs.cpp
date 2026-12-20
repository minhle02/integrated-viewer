#include "iv/scrcpy/core/ServerArgs.h"

#include <format>

namespace iv::scrcpy {
namespace {

// The start of every command: the server is a Java program that the device's
// own runtime starts.
std::string start() {
  return std::format(
      "CLASSPATH={} app_process / com.genymobile.scrcpy.Server {}",
      ServerArgs::REMOTE_PATH, ServerArgs::VERSION);
}

}  // namespace

std::string ServerArgs::socketName(const uint32_t i_scid) {
  return std::format("scrcpy_{:08x}", i_scid);
}

std::string ServerArgs::mirror(const uint32_t i_scid,
                               const uint32_t i_displayId,
                               const uint32_t i_maxSize) {
  return std::format(
      "{} scid={:08x} log_level=info tunnel_forward=true audio=false "
      "control=true video_codec=h264 display_id={} max_size={} "
      "clipboard_autosync=false cleanup=true",
      start(), i_scid, i_displayId, i_maxSize);
}

std::string ServerArgs::listDisplays(const uint32_t i_scid) {
  // No cleanup: the server would remove its own file, which a mirror needs.
  return std::format(
      "{} scid={:08x} log_level=info list_displays=true cleanup=false", start(),
      i_scid);
}

}  // namespace iv::scrcpy
