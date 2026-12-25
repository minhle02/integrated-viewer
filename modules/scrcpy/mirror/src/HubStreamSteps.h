#pragma once

#include <cstdint>

#include "HubBook.h"
#include "iv/ports/Reactor.h"
#include "iv/scrcpy/mirror/MirrorHubUpdate.h"

namespace iv::scrcpy {

// The steps of the streams of a mirror's plugins: a process, a TCP port or a
// socket of the device. A process asks for the device's features first: with
// shell protocol 2, its errors and its exit code come apart.
class HubStreamSteps {
 public:
  static void open(MirrorHubState& o_state, HubOpenStream&& i_open,
                   HubOuts& o_out);
  static void write(MirrorHubState& o_state, HubStreamWrite&& i_write,
                    HubOuts& o_out);
  static void fill(MirrorHubState& o_state, const HubStreamFill& i_fill,
                   HubOuts& o_out);
  // The app closed it: no news.
  static void close(MirrorHubState& o_state, const HubStreamClose& i_close,
                    HubOuts& o_out);

  static void onStream(MirrorHubState& o_state, uint32_t i_mirror,
                       uint32_t i_stream, ports::IoEvent&& i_event,
                       HubOuts& o_out);
  static void timedOut(MirrorHubState& o_state, uint32_t i_mirror,
                       uint32_t i_stream, HubOuts& o_out);

  // Ends all streams with no news: the device is gone, or the mirror left.
  static void drop(MirrorHubState& o_state, uint32_t i_mirror, HubOuts& o_out);
};

}  // namespace iv::scrcpy
