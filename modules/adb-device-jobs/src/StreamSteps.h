#pragma once

#include <cstdint>

#include "JobBook.h"
#include "iv/adbdevicejobs/AdbDeviceJobsUpdate.h"
#include "iv/ports/Reactor.h"

namespace iv::adbdevicejobs {

// The steps of the streams of a client: a process, a TCP port or a
// socket of the device. A process asks for the device's features first: with
// shell protocol 2, its errors and its exit code come apart.
class StreamSteps {
 public:
  static void open(AdbDeviceJobsState& o_state, JobsOpenStream&& i_open,
                   JobOuts& o_out);
  static void write(AdbDeviceJobsState& o_state, JobsStreamWrite&& i_write,
                    JobOuts& o_out);
  static void fill(AdbDeviceJobsState& o_state, const JobsStreamFill& i_fill,
                   JobOuts& o_out);
  // The app closed it: no news.
  static void close(AdbDeviceJobsState& o_state, const JobsStreamClose& i_close,
                    JobOuts& o_out);

  static void onStream(AdbDeviceJobsState& o_state, uint32_t i_client,
                       uint32_t i_stream, ports::IoEvent&& i_event,
                       JobOuts& o_out);
  static void timedOut(AdbDeviceJobsState& o_state, uint32_t i_client,
                       uint32_t i_stream, JobOuts& o_out);

  // Ends all streams with no news: the device changed, or the client left.
  static void drop(AdbDeviceJobsState& o_state, uint32_t i_client,
                   JobOuts& o_out);
};

}  // namespace iv::adbdevicejobs
