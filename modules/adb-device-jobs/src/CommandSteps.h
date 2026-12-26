#pragma once

#include <cstdint>

#include "JobBook.h"
#include "iv/adbdevicejobs/AdbDeviceJobsUpdate.h"
#include "iv/ports/Reactor.h"

namespace iv::adbdevicejobs {

// The steps of the shell commands of a client, one after the other.
class CommandSteps {
 public:
  static void shell(AdbDeviceJobsState& o_state, JobsShell&& i_shell,
                    JobOuts& o_out);
  static void onCommand(AdbDeviceJobsState& o_state, uint32_t i_client,
                        ports::IoEvent&& i_event, JobOuts& o_out);
  static void commandTimedOut(AdbDeviceJobsState& o_state, uint32_t i_client,
                              JobOuts& o_out);

  // Ends all of it with no news, for a client that leaves.
  static void drop(AdbDeviceJobsState& o_state, uint32_t i_client,
                   JobOuts& o_out);
};

}  // namespace iv::adbdevicejobs
