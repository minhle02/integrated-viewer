#pragma once

#include <chrono>
#include <cstdint>
#include <string>
#include <vector>

#include "iv/scrcpy/api/MirrorEvent.h"
#include "iv/scrcpy/api/MirrorRequest.h"
#include "iv/scrcpy/core/ControlMessage.h"

namespace iv::scrcpy {

// The app's way to the mirror of a device. No call waits for a device. Any
// thread may call it.
class Mirror {
 public:
  Mirror() = default;
  Mirror(const Mirror&) = delete;
  Mirror& operator=(const Mirror&) = delete;
  virtual ~Mirror() = default;

  // Ends the mirror there is, and starts another. Its news is told with the
  // ticket of the request.
  virtual void start(const MirrorRequest& i_request) = 0;

  // Ends the mirror. The messages sent before are still delivered.
  virtual void stop() = 0;

  // Gives a message to the device. It is dropped if no mirror is running.
  virtual void send(ControlMessage i_message) = 0;

  // Asks the device for its displays. The answer is DisplaysListed with the
  // ticket. A newer request takes the place of an older one.
  virtual void listDisplays(const std::string& i_serial,
                            const uint64_t i_ticket) = 0;

  // Runs a shell command on the device, apart from the mirror. Commands run
  // one after the other, in the order given. The output is only logged.
  virtual void shell(const std::string& i_serial,
                     const std::string& i_command) = 0;

  // Runs a shell command as shell does, in the same queue, and keeps what it
  // writes. The answer is ShellDone with i_ticket. The command has i_time
  // from the moment it starts to run, and a long output is cut.
  virtual void exec(const std::string& i_serial, const std::string& i_command,
                    const uint64_t i_ticket,
                    const std::chrono::milliseconds i_time) = 0;

  // Takes the waiting events, oldest first.
  virtual std::vector<MirrorEvent> drain() = 0;
};

}  // namespace iv::scrcpy
