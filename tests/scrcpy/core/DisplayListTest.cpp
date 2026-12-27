#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

#include "iv/scrcpy/core/DisplayList.h"
#include "iv/scrcpy/core/ServerArgs.h"

namespace iv::scrcpy {
namespace {

// The displays part of `dumpsys display`, as on a device whose
// "mPrimaryDisplayDevice" has no "(local:<id>)": a built-in screen, and a
// virtual display of the scrcpy server.
constexpr const char* TWO_DISPLAYS =
    "Logical Displays: size=2\n"
    "  Display 0:\n"
    "    mDisplayId=0\n"
    "    mLayerStack=0\n"
    "    mPrimaryDisplayDevice=Built-in Screen\n"
    "    mBaseDisplayInfo=DisplayInfo{\"Built-in Screen\", displayId 0, "
    "FLAG_SECURE, real 1920 x 1200, largest app 1920 x 1200, rotation 0}\n"
    "    mOverrideDisplayInfo=DisplayInfo{\"Built-in Screen\", displayId 0, "
    "real 1920 x 1080, largest app 1920 x 1080, rotation 0}\n"
    "  Display 19:\n"
    "    mDisplayId=19\n"
    "    mPrimaryDisplayDevice=scrcpy(virtual:com.android.shell,2000,scrcpy,"
    "13)\n"
    "    mBaseDisplayInfo=DisplayInfo{\"scrcpy\", displayId 19, real 800 x "
    "600}\n";

}  // namespace

TEST_CASE("DisplayList: a display has its id and size") {
  CHECK(DisplayList::parse(TWO_DISPLAYS) ==
        std::vector<Display>{{0U, 1920U, 1080U, "Built-in Screen"}});
}

TEST_CASE(
    "DisplayList: the size comes from the base info when there is no "
    "override") {
  const std::string text =
      "  Display 2:\n"
      "    mDisplayId=2\n"
      "    mBaseDisplayInfo=DisplayInfo{\"x\", displayId 2, app 1080 x 2300, "
      "real 1080 x 2400, largest app 1080 x 2400}\n"
      "    mOverrideDisplayInfo=null\n";
  CHECK(DisplayList::parse(text) ==
        std::vector<Display>{{2U, 1080U, 2400U, std::nullopt}});
}

TEST_CASE("DisplayList: the id is the mDisplayId, not the one of the header") {
  const std::string text =
      "  Display 0:\n"
      "    mDisplayId=7\n";
  CHECK(DisplayList::parse(text) ==
        std::vector<Display>{{7U, 0U, 0U, std::nullopt}});
}

TEST_CASE("DisplayList: the list is sorted by id, and takes CRLF") {
  const std::string text =
      "  Display 1:\r\n"
      "    mDisplayId=3\r\n"
      "    mBaseDisplayInfo=DisplayInfo{x, real 100 x 200}\r\n"
      "  Display 0:\r\n"
      "    mDisplayId=0\r\n"
      "    mBaseDisplayInfo=DisplayInfo{x, real 300 x 400}\r\n";
  CHECK(DisplayList::parse(text) ==
        std::vector<Display>{{0U, 300U, 400U, std::nullopt},
                             {3U, 100U, 200U, std::nullopt}});
}

TEST_CASE("DisplayList: the device is the text from the = to the (") {
  const std::string text =
      "  Display 0:\n"
      "    mDisplayId=0\n"
      "    mPrimaryDisplayDevice=Built-in Screen(local:4627039422300187648)\n"
      "  Display 1:\n"
      "    mDisplayId=1\n"
      "    mPrimaryDisplayDevice=HDMI Screen\r\n"
      "  Display 2:\n"
      "    mDisplayId=2\n"
      "    mPrimaryDisplayDevice=(local:5)\n";
  const auto displays = DisplayList::parse(text);
  REQUIRE(displays.size() == 3U);
  CHECK(displays[0].device == "Built-in Screen");
  CHECK(displays[0].isBuiltIn());
  CHECK(displays[1].device == "HDMI Screen");
  CHECK_FALSE(displays[1].isBuiltIn());
  CHECK_FALSE(displays[2].device.has_value());  // the text is empty
}

TEST_CASE(
    "DisplayList: the built-in screen is first, then the others, then "
    "those with no device; each part by id") {
  const std::string text =
      "  Display 0:\n"
      "    mDisplayId=0\n"
      "  Display 1:\n"
      "    mDisplayId=1\n"
      "    mPrimaryDisplayDevice=HDMI Screen(local:1)\n"
      "  Display 2:\n"
      "    mDisplayId=2\n"
      "    mPrimaryDisplayDevice=Built-in Screen(local:2)\n"
      "  Display 3:\n"
      "    mDisplayId=3\n"
      "  Display 4:\n"
      "    mDisplayId=4\n"
      "    mPrimaryDisplayDevice=Overlay #1(local:4)\n";
  const auto displays = DisplayList::parse(text);
  std::vector<uint32_t> ids;
  ids.reserve(displays.size());
  for (const Display& display : displays) {
    ids.push_back(display.id);
  }
  CHECK(ids == std::vector<uint32_t>{2U, 1U, 4U, 0U, 3U});
}

TEST_CASE("DisplayList: lines after the last block do not change it") {
  const std::string text =
      "  Display 0:\n"
      "    mDisplayId=0\n"
      "    mBaseDisplayInfo=DisplayInfo{x, real 10 x 20}\n"
      "Display Power Controller 0:\n"
      "    mDisplayId=5\n"
      "    mBaseDisplayInfo=DisplayInfo{x, real 30 x 40}\n";
  CHECK(DisplayList::parse(text) ==
        std::vector<Display>{{0U, 10U, 20U, std::nullopt}});
}

TEST_CASE("DisplayList: other lines are not displays") {
  CHECK(DisplayList::parse("").empty());
  CHECK(DisplayList::parse(
            "DISPLAY MANAGER (dumpsys display)\n  mSafeMode=false\n"
            "    mDisplayId=0\n"  // no block yet
            "Display x:\n"
            "  Display 3 x:\n"
            "Display 4294967296:\n"  // does not fit in 32 bits
            "    mDisplayId=1\n")
            .empty());
  // A block with no mDisplayId, or a bad one, is not a display.
  CHECK(DisplayList::parse("  Display 1:\n    mDisplayId=x\n").empty());
}

TEST_CASE("DisplayList: finds the error of the server") {
  CHECK(DisplayList::serverError("[server] ERROR: Could not open video\r\n") ==
        "Could not open video");
  CHECK_FALSE(DisplayList::serverError("[server] INFO: Device: x").has_value());
}

TEST_CASE("ServerArgs: the command of a mirror") {
  CHECK(ServerArgs::mirror(0xA1B2C3D4U, 2U, 1024U) ==
        "CLASSPATH=/data/local/tmp/iv-scrcpy-server.jar app_process / "
        "com.genymobile.scrcpy.Server 4.1 scid=a1b2c3d4 log_level=info "
        "tunnel_forward=true audio=false control=true video_codec=h264 "
        "display_id=2 max_size=1024 clipboard_autosync=false cleanup=true");
  CHECK(ServerArgs::socketName(0x1AU) == "scrcpy_0000001a");
}

TEST_CASE("ServerArgs: the command that lists the displays") {
  CHECK(ServerArgs::listDisplays() == "dumpsys display");
}

}  // namespace iv::scrcpy
