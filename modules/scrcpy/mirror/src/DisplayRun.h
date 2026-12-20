#pragma once

#include <cstdint>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>

#include "MirrorContext.h"
#include "iv/base/Error.h"
#include "iv/ports/LiveSource.h"

namespace iv::scrcpy {

// The listing of the displays of a device, on a thread of its own: it runs the
// shell command that prints them, reads all of its text, and tells the HWC
// displays in it. It does not use the server. Its only event is
// DisplaysListed.
class DisplayRun {
 public:
  // i_before may be null. It is cancelled, and waited for on the new thread.
  DisplayRun(const MirrorContext& i_context, std::string i_serial,
             const uint64_t i_ticket, std::unique_ptr<DisplayRun> i_before);
  DisplayRun(const DisplayRun&) = delete;
  DisplayRun& operator=(const DisplayRun&) = delete;
  ~DisplayRun();

  // Ends the listing without waiting. Its event is still told, with an error.
  void cancel();

 private:
  std::optional<base::Error> work(std::vector<Display>& o_displays);
  bool isCancelled();

  MirrorContext m_context;
  std::string m_serial;
  uint64_t m_ticket;
  std::unique_ptr<DisplayRun> m_before;

  std::mutex m_mutex;
  bool m_cancelled = false;
  std::shared_ptr<ports::LiveSource> m_shell;

  std::jthread m_thread;  // last, so that it ends before what it uses
};

}  // namespace iv::scrcpy
