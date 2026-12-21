#include "ForkStart.h"

#include <expected>
#include <memory>
#include <utility>

#include "iv/base/Log.h"

namespace iv::apps {

std::optional<logcat::ForkTicket> ForkStart::read(
    const std::string_view i_text) {
  auto ticket = logcat::ForkTicket::decode(i_text);
  if (!ticket) {
    IV_LOG_WARNING("not a fork ticket, so a plain window starts: {}", i_text);
  }
  return ticket;
}

integrated::IntegratedState ForkStart::shell(
    const std::optional<logcat::ForkTicket>& i_ticket) {
  integrated::IntegratedState state;
  if (i_ticket) {
    state.page = integrated::PAGE_LOGCAT;
    // Kept until the first list of devices says whether it is ready.
    state.chosen = i_ticket->serial;
  }
  return state;
}

void ForkStart::check(const logcat::ForkTicket& i_ticket,
                      ports::TempFileStore& i_captures, ports::Executor& i_pool,
                      const WindowTask::Post& i_post,
                      const mvu::Dispatch<logcat::AppMsg>& i_logcat) {
  i_pool.post(std::make_unique<WindowTask>(
      [ticket = i_ticket, &i_captures, logcat = i_logcat]() {
        const ports::FileRef source{ports::VOLUME_ID_CAPTURES, ticket.capture};
        std::expected<bool, base::Error> written = i_captures.isWritten(source);
        return [ticket, logcat, written = std::move(written)]() {
          if (written) {
            logcat.send(logcat::ForkArrived{ticket, *written});
          } else {
            IV_LOG_WARNING("the capture of the fork cannot be checked: {}",
                           written.error().message);
            logcat.send(logcat::ForkFailed{written.error()});
          }
        };
      },
      i_post));
}

}  // namespace iv::apps
