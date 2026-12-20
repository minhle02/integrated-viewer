#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <variant>
#include <vector>

#include "iv/base/Error.h"
#include "iv/ports/DeviceService.h"
#include "iv/scrcpy/core/DisplayList.h"
#include "iv/scrcpy/core/Geometry.h"

namespace iv::scrcpy {

// What the mirror is doing. Idle: none was asked for yet.
struct MirrorIdle {};
// The server file is being copied to the device.
struct MirrorPushing {};
// The server starts, and the channels connect.
struct MirrorStarting {};
struct MirrorRunning {
  std::string deviceName;
};
// The mirror is over. The last picture stays shown.
struct MirrorStopped {
  std::optional<base::Error> error;  // why, if the user did not ask for it
};
using MirrorPhase = std::variant<MirrorIdle, MirrorPushing, MirrorStarting,
                                 MirrorRunning, MirrorStopped>;

struct MirrorState {
  std::vector<ports::Device> devices;
  std::optional<base::Error> devicesError;  // why they cannot be known
  std::optional<std::string> chosen;        // the serial of the device picked
  std::vector<Display> displays;            // of the device picked, once known
  uint32_t displayId = 0U;                  // the logical id of the one picked
  MirrorPhase phase;
  // The size of the pictures that the device sends now, and last if it ended.
  // 0 before the first mirror, and from the start of the next one until its
  // first news of it.
  uint32_t videoWidth = 0U;
  uint32_t videoHeight = 0U;
  bool keyboardOn = true;
  bool panelOpen = false;  // the window of the plugins
  // The last point of a touch that is down: the device never keeps a finger
  // down, so a touch that ends in another way than a release is ended from it.
  std::optional<VideoPoint> pressed;
  uint64_t ticket = 0U;      // of the mirror asked for last
  uint64_t listTicket = 0U;  // of the list of displays asked for last
};

}  // namespace iv::scrcpy
