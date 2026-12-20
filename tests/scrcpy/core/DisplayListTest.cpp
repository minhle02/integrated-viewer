#include <catch2/catch_test_macros.hpp>

#include "iv/scrcpy/core/DisplayList.h"
#include "iv/scrcpy/core/ServerArgs.h"

namespace iv::scrcpy {

TEST_CASE("DisplayList: reads the line of a display") {
  const auto display = DisplayList::parse("    --display-id=0    (800x1340)");
  CHECK(display == Display{0U, 800U, 1340U});
  CHECK(
      DisplayList::parse("[server] INFO:     --display-id=12 (1920x1080)\r") ==
      Display{12U, 1920U, 1080U});
}

TEST_CASE("DisplayList: other lines are not a display") {
  CHECK_FALSE(
      DisplayList::parse("[server] INFO: List of displays:").has_value());
  CHECK_FALSE(DisplayList::parse("    --display-id=").has_value());
  CHECK_FALSE(DisplayList::parse("    --display-id=3 (800x)").has_value());
  CHECK_FALSE(DisplayList::parse("    --display-id=3 800x600").has_value());
  CHECK_FALSE(DisplayList::parse("").has_value());
}

TEST_CASE("DisplayList: finds the error of the server") {
  CHECK(DisplayList::serverError("[server] ERROR: Could not open video\r\n") ==
        "Could not open video");
  CHECK_FALSE(DisplayList::serverError("[server] INFO: Device: x").has_value());
}

TEST_CASE("ServerArgs: the command of a mirror") {
  CHECK(ServerArgs::mirror(0xA1B2C3D4U, 2U, 1024U) ==
        "CLASSPATH=/data/local/tmp/iv-scrcpy-server.jar app_process / "
        "com.genymobile.scrcpy.Server 3.1 scid=a1b2c3d4 log_level=info "
        "tunnel_forward=true audio=false control=true video_codec=h264 "
        "display_id=2 max_size=1024 clipboard_autosync=false cleanup=true");
  CHECK(ServerArgs::socketName(0x1AU) == "scrcpy_0000001a");
}

TEST_CASE("ServerArgs: the command that lists the displays") {
  const std::string command = ServerArgs::listDisplays(0x1AU);
  CHECK(command.find("Server 3.1 scid=0000001a") != std::string::npos);
  CHECK(command.find("list_displays=true") != std::string::npos);
}

}  // namespace iv::scrcpy
