#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "iv/ports/ShellLink.h"
#include "iv/terminal/api/ShellEvent.h"
#include "iv/terminal/api/ShellRequest.h"

namespace iv::terminal {

// The app's way to the shell of a device. No call waits for a device. Any
// thread may call it. What the shell writes does not come as an event: it goes
// through the feed.
class Shell {
 public:
  Shell() = default;
  Shell(const Shell&) = delete;
  Shell& operator=(const Shell&) = delete;
  virtual ~Shell() = default;

  // Ends the shell there is, and starts another. Its news is told with the
  // ticket of the request.
  virtual void start(const ShellRequest& i_request) = 0;

  // Ends the shell. Its last event is Ended.
  virtual void stop() = 0;

  // Gives bytes to the shell. They are dropped if no shell runs.
  virtual void write(std::string i_bytes) = 0;

  // Gives the shell's pty a new size.
  virtual void resize(const uint16_t i_cols, const uint16_t i_rows) = 0;

  // Asks the device to restart its adb daemon as i_user, and tells when it is
  // back. The events have i_ticket.
  virtual void restartAdbd(const std::string& i_serial,
                           const ports::AdbdUser i_user,
                           const uint64_t i_ticket) = 0;

  // Takes the waiting events, oldest first.
  virtual std::vector<ShellEvent> drain() = 0;
};

}  // namespace iv::terminal
