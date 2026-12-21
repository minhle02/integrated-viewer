#pragma once

#include <optional>
#include <string_view>

#include "WindowTask.h"
#include "iv/integrated/app/IntegratedState.h"
#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/ForkTicket.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ports/Executor.h"
#include "iv/ports/TempFileStore.h"

namespace iv::apps {

// The start of a fork window, from the ticket that another window gave it.
class ForkStart {
 public:
  // The ticket in i_text, or none, with the reason in the log.
  static std::optional<logcat::ForkTicket> read(std::string_view i_text);

  // The shell that a window starts with: a fork shows the Logcat page, with
  // the device of its ticket chosen.
  static integrated::IntegratedState shell(
      const std::optional<logcat::ForkTicket>& i_ticket);

  // Asks on i_pool whether the capture of the ticket is still written, as that
  // may wait for the disk or the browser. Then, on the window's thread, sends
  // ForkArrived, or ForkFailed if the capture cannot be checked. i_captures
  // and i_pool must outlive the task.
  static void check(const logcat::ForkTicket& i_ticket,
                    ports::TempFileStore& i_captures, ports::Executor& i_pool,
                    const WindowTask::Post& i_post,
                    const mvu::Dispatch<logcat::AppMsg>& i_logcat);
};

}  // namespace iv::apps
