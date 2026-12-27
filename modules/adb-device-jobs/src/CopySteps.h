#pragma once

#include <cstdint>

#include "JobBook.h"
#include "iv/adbdevicejobs/AdbDeviceJobsUpdate.h"
#include "iv/ports/Reactor.h"

namespace iv::adbdevicejobs {

// The steps of the copies of files to the device of a client, one after the
// other. A task on the file worker reads each piece of 64 KB. The next piece
// is read when the one before is written.
class CopySteps {
 public:
  static void push(AdbDeviceJobsState& o_state, JobsPush&& i_push,
                   JobOuts& o_out);
  static void onCopy(AdbDeviceJobsState& o_state, uint32_t i_client,
                     ports::IoEvent&& i_event, JobOuts& o_out);
  static void pieceRead(AdbDeviceJobsState& o_state, JobsPieceRead&& i_piece,
                        JobOuts& o_out);
  static void timedOut(AdbDeviceJobsState& o_state, uint32_t i_client,
                       JobOuts& o_out);

  // Ends all copies with no news: the device changed, or the client left.
  static void drop(AdbDeviceJobsState& o_state, uint32_t i_client,
                   JobOuts& o_out);
};

}  // namespace iv::adbdevicejobs
