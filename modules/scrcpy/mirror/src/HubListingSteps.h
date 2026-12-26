#pragma once

#include <cstdint>

#include "HubBook.h"
#include "iv/ports/Reactor.h"
#include "iv/scrcpy/mirror/MirrorHubUpdate.h"

namespace iv::scrcpy {

// The steps of the list of the displays of a mirror.
class HubListingSteps {
 public:
  // A new list ends the one that runs, with an error.
  static void list(MirrorHubState& o_state, HubListDisplays&& i_list,
                   HubOuts& o_out);
  static void onListing(MirrorHubState& o_state, uint32_t i_mirror,
                        ports::IoEvent&& i_event, HubOuts& o_out);
  static void timedOut(MirrorHubState& o_state, uint32_t i_mirror,
                       HubOuts& o_out);

  // Ends the list with no news, for a mirror that leaves.
  static void drop(MirrorHubState& o_state, uint32_t i_mirror, HubOuts& o_out);
};

}  // namespace iv::scrcpy
