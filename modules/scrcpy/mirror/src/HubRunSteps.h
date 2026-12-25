#pragma once

#include <cstdint>

#include "HubBook.h"
#include "iv/ports/Reactor.h"
#include "iv/scrcpy/mirror/MirrorHubUpdate.h"

namespace iv::scrcpy {

// The steps of the run of a mirror: the copy of the server, its start, the
// two channels, the video to the decoder, and the control messages.
class HubRunSteps {
 public:
  // A run before it ends with no error.
  static void start(MirrorHubState& o_state, HubStart&& i_start,
                    HubOuts& o_out);
  // Waits for the control messages to be written first, for a short time.
  static void stop(MirrorHubState& o_state, uint32_t i_mirror, HubOuts& o_out);
  static void control(MirrorHubState& o_state, const HubControl& i_control,
                      HubOuts& o_out);

  // i_number is the channel or the timer; i_tag is its tag.
  static void onChannel(MirrorHubState& o_state, const HubTag& i_tag,
                        uint32_t i_number, ports::IoEvent&& i_event,
                        HubOuts& o_out);
  static void onTimer(MirrorHubState& o_state, const HubTag& i_tag,
                      uint32_t i_number, HubOuts& o_out);
  static void decoded(MirrorHubState& o_state, HubDecoded&& i_decoded,
                      HubOuts& o_out);

  // Ends the run of a mirror that leaves: no news, and the decoder is not
  // reset.
  static void drop(MirrorHubState& o_state, uint32_t i_mirror, HubOuts& o_out);
};

}  // namespace iv::scrcpy
