#include <catch2/catch_test_macros.hpp>
#include <string>
#include <vector>

#include "iv/scrcpy/core/DisplayList.h"
#include "iv/scrcpy/core/ServerArgs.h"

namespace iv::scrcpy {
namespace {

// The lines of `dumpsys SurfaceFlinger --display-id` of the SM-X133 (Android
// 16), with a second screen as a tablet with two could have it.
constexpr const char* HWC_ONE =
    "Display 4627039422300187648 (HWC display 0): port=0 pnpId=MTK "
    "screenPartStatus=UNSUPPORTED displayName=\"MTKDEV\"\n";
constexpr const char* VIRTUAL =
    "Display 11529215048539804811 (Virtual display): "
    "displayName=\"scrcpy\"\n";

// The part of `dumpsys display` that names the logical displays, as on the
// SM-X133: a built-in screen, and a virtual display of the scrcpy server.
constexpr const char* LOGICAL_ONE =
    "  Logical Displays: size=2\n"
    "  Display 0:\n"
    "    mDisplayId=0\n"
    "    mPrimaryDisplayDevice=Built-in "
    "Screen(local:4627039422300187648)\n"
    "    mIsEnabled=true\n"
    "  Display 19:\n"
    "    mDisplayId=19\n"
    "    mPrimaryDisplayDevice=scrcpy(virtual:com.android.shell,2000,scrcpy,"
    "13)\n";

}  // namespace

TEST_CASE("DisplayList: an HWC display gets its logical display") {
  const std::string text = std::string(HWC_ONE) + "\n" + LOGICAL_ONE;
  CHECK(DisplayList::parse(text) ==
        std::vector<Display>{{0U, 4627039422300187648ULL, 0U, "MTKDEV"}});
}

TEST_CASE("DisplayList: a virtual display is left out") {
  const std::string text = std::string(HWC_ONE) + VIRTUAL + "\n" + LOGICAL_ONE;
  const auto displays = DisplayList::parse(text);
  REQUIRE(displays.size() == 1U);
  CHECK(displays[0].surfaceFlingerId == 4627039422300187648ULL);
}

TEST_CASE("DisplayList: an id above 2^63 does not overflow") {
  // The id of a virtual display is above 2^63. A line of an HWC display with
  // such an id is read as it is, and 2^64 is not a number.
  const std::string text =
      "Display 11529215048539804811 (HWC display 2): displayName=\"big\"\n"
      "Display 18446744073709551616 (HWC display 3): displayName=\"over\"\n"
      "  Display 5:\n"
      "    mPrimaryDisplayDevice=Big(local:11529215048539804811)\n"
      "  Display 6:\n"
      "    mPrimaryDisplayDevice=Over(local:18446744073709551616)\n";
  const auto displays = DisplayList::parse(text);
  REQUIRE(displays.size() == 1U);
  CHECK(displays[0] == Display{2U, 11529215048539804811ULL, 5U, "big"});
}

TEST_CASE("DisplayList: an HWC display with no logical display is left out") {
  const std::string text =
      std::string(HWC_ONE) +
      "Display 4627039422300187649 (HWC display 1): displayName=\"off\"\n" +
      "\n" + LOGICAL_ONE;
  const auto displays = DisplayList::parse(text);
  REQUIRE(displays.size() == 1U);
  CHECK(displays[0].hwcId == 0U);
}

TEST_CASE("DisplayList: the HWC id and the logical id can differ") {
  // Logical ids go in order of creation, virtual displays too: the second
  // screen is HWC display 1 and logical display 3. The lines come in any order,
  // and the list is sorted by HWC id.
  const std::string text =
      "Display 4627039422300187649 (HWC display 1): displayName=\"Second\"\r\n"
      "Display 4627039422300187648 (HWC display 0): displayName=\"First\"\r\n"
      "\r\n"
      "  Display 3:\r\n"
      "    mPrimaryDisplayDevice=External(local:4627039422300187649)\r\n"
      "  Display 0:\r\n"
      "    mPrimaryDisplayDevice=Built-in(local:4627039422300187648)\r\n";
  CHECK(DisplayList::parse(text) ==
        std::vector<Display>{{0U, 4627039422300187648ULL, 0U, "First"},
                             {1U, 4627039422300187649ULL, 3U, "Second"}});
}

TEST_CASE("DisplayList: other lines are not displays") {
  CHECK(DisplayList::parse("").empty());
  CHECK(DisplayList::parse(
            "DISPLAY MANAGER (dumpsys display)\n  mSafeMode=false\n"
            "Display (HWC display 0)\n"
            "Display 12 (HWC display )\n"
            "Display 12 (HWC display 0\n"
            "Display x:\n"
            "  Display 3 x:\n"
            "    mPrimaryDisplayDevice=nothing\n"
            "    mPrimaryDisplayDevice=Name(local:\n")
            .empty());
}

TEST_CASE("DisplayList: a name is optional") {
  const std::string text =
      "Display 7 (HWC display 0): port=0\n"
      "  Display 1:\n"
      "    mPrimaryDisplayDevice=Screen(local:7)\n";
  CHECK(DisplayList::parse(text) == std::vector<Display>{{0U, 7U, 1U, ""}});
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

TEST_CASE("ServerArgs: the command that lists the displays is a plain shell") {
  CHECK(ServerArgs::listDisplays() ==
        "dumpsys SurfaceFlinger --display-id; echo; dumpsys display");
}

}  // namespace iv::scrcpy
