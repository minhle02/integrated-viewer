#pragma once

#include <cstdint>

#include "HubBook.h"
#include "iv/ports/Reactor.h"
#include "iv/scrcpy/mirror/MirrorHubUpdate.h"

namespace iv::scrcpy {

// The steps of the copies of the files of a mirror's plugins, one after the
// other. A task on the file worker reads each piece of 64 KB. The next piece
// is read when the one before is written.
class HubCopySteps {
 public:
  static void push(MirrorHubState& o_state, HubPush&& i_push, HubOuts& o_out);
  static void onCopy(MirrorHubState& o_state, uint32_t i_mirror,
                     ports::IoEvent&& i_event, HubOuts& o_out);
  static void pieceRead(MirrorHubState& o_state, HubPieceRead&& i_piece,
                        HubOuts& o_out);
  static void timedOut(MirrorHubState& o_state, uint32_t i_mirror,
                       HubOuts& o_out);

  // Ends all copies with no news: the device is gone, or the mirror left.
  static void drop(MirrorHubState& o_state, uint32_t i_mirror, HubOuts& o_out);
};

}  // namespace iv::scrcpy
