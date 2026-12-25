#pragma once

#include <cstdint>

#include "HubBook.h"
#include "iv/ports/Reactor.h"
#include "iv/scrcpy/mirror/MirrorHubUpdate.h"

namespace iv::scrcpy {

// The steps of the shell work of a mirror: the list of its displays, and the
// shell commands of its plugins, one after the other.
class HubShellSteps {
 public:
  // A new list ends the one that runs, with an error.
  static void list(MirrorHubState& o_state, HubListDisplays&& i_list,
                   HubOuts& o_out);
  static void onListing(MirrorHubState& o_state, uint32_t i_mirror,
                        ports::IoEvent&& i_event, HubOuts& o_out);
  static void listingTimedOut(MirrorHubState& o_state, uint32_t i_mirror,
                              HubOuts& o_out);

  static void shell(MirrorHubState& o_state, HubShell&& i_shell,
                    HubOuts& o_out);
  static void onCommand(MirrorHubState& o_state, uint32_t i_mirror,
                        ports::IoEvent&& i_event, HubOuts& o_out);
  static void commandTimedOut(MirrorHubState& o_state, uint32_t i_mirror,
                              HubOuts& o_out);

  // Ends all of it with no news, for a mirror that leaves.
  static void drop(MirrorHubState& o_state, uint32_t i_mirror, HubOuts& o_out);
};

}  // namespace iv::scrcpy
