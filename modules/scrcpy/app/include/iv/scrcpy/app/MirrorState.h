#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/ports/DeviceService.h"
#include "iv/scrcpy/core/DisplayList.h"
#include "iv/scrcpy/core/FingerLine.h"
#include "iv/scrcpy/core/Geometry.h"

namespace iv::scrcpy {

// What the mirror is doing. Idle: none was asked for yet.
struct MirrorIdle {};
// The server file is being copied to the device.
struct MirrorPushing {};
// The server starts, and the channels connect.
struct MirrorStarting {};
// A backend is asked for the mirror that it shares.
struct MirrorJoining {};
struct MirrorRunning {
  std::string deviceName;
};
// The mirror is over. The last picture stays shown.
struct MirrorStopped {
  std::optional<base::Error> error;  // why, if the user did not ask for it
};
using MirrorPhase = std::variant<MirrorIdle, MirrorPushing, MirrorStarting,
                                 MirrorJoining, MirrorRunning, MirrorStopped>;

// A swipe of three fingers whose press is held.
struct SwipeTouch {
  VideoPoint from;  // where the press was
  VideoPoint at;    // where the mouse is now
  // The step from one finger to the next, and the move that keeps them inside
  // the picture. Known when the drag is long enough to tell its direction: the
  // fingers are down from then on.
  std::optional<VideoStep> step;
  VideoStep shift;
};

struct MirrorState {
  std::vector<ports::Device> devices = {};
  std::optional<base::Error> devicesError = {};  // why they cannot be known
  std::optional<std::string> chosen = {};  // the serial of the device picked
  std::vector<Display> displays = {};      // of the device picked, once known
  // The logical id of the display picked. Empty: none.
  std::optional<uint32_t> displayId = 0U;
  // The device that displayId is for. The same device again keeps the
  // display; another device is new to the mirror.
  std::optional<std::string> displayOf = {};
  // The display was picked, by the user or by the app, or a mirror ran on it:
  // a list of displays does not change it. False: it came by default.
  bool displayKept = false;
  // A new device gives display 0, and a list without it gives the built-in
  // display. False: a new device gives no display.
  bool takesBuiltIn = true;
  MirrorPhase phase = {};
  // The size of the pictures that the device sends now, and last if it ended.
  // 0 before the first mirror, and from the start of the next one until its
  // first news of it.
  uint32_t videoWidth = 0U;
  uint32_t videoHeight = 0U;
  bool keyboardOn = true;
  bool panelOpen = false;  // the window of the plugins
  // The drawing of the plugins over the picture. It shows at each start.
  bool overlayShown = true;
  // The last point of a touch that is down: the device never keeps a finger
  // down, so a touch that ends in another way than a release is ended from it.
  std::optional<VideoPoint> pressed = {};
  // The next press is a swipe of three fingers. Asked for by the button, for
  // one swipe only.
  bool swipeArmed = false;
  std::optional<SwipeTouch> swipe = {};
  uint64_t ticket = 0U;      // of the mirror asked for last
  uint64_t listTicket = 0U;  // of the list of displays asked for last
};

}  // namespace iv::scrcpy
