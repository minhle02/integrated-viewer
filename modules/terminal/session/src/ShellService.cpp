#include "iv/terminal/session/ShellService.h"

#include <span>
#include <utility>
#include <variant>

#include "iv/base/Log.h"
#include "iv/mvu/Overloaded.h"

namespace iv::terminal {

ShellService::ShellService(io::Router& o_router, Feed& o_feed,
                           std::function<void()> i_wake,
                           const ShellTimes& i_times)
    : m_router(o_router),
      m_feed(o_feed),
      m_wake(std::move(i_wake)),
      m_news([this] { publish(); }),
      m_shell(o_router.add<ShellUpdate>(
          m_news, [&i_times](io::Reply<ShellMsg> i_self) {
            return ShellUpdate::initial(std::move(i_self), i_times);
          })) {
  // Told under the feed's lock, so that full and room come in order.
  m_feed.onFill([this](const bool i_full) {
    if (i_full) {
      m_router.post(m_shell, ShellFeedFull{});
    } else {
      m_router.post(m_shell, ShellFeedRoom{});
    }
  });
}

ShellService::~ShellService() { m_feed.onFill(nullptr); }

void ShellService::start(const ShellRequest& i_request) {
  IV_LOG_INFO("starting a shell on device {}", i_request.serial);
  m_router.post(m_shell, ShellStart{i_request});
}

void ShellService::stop() { m_router.post(m_shell, ShellStop{}); }

void ShellService::write(std::string i_bytes) {
  m_router.post(m_shell, ShellWrite{std::move(i_bytes)});
}

void ShellService::resize(const uint16_t i_cols, const uint16_t i_rows) {
  m_router.post(m_shell, ShellResize{i_cols, i_rows});
}

void ShellService::restartAdbd(const std::string& i_serial,
                               const ports::AdbdUser i_user,
                               const uint64_t i_ticket) {
  m_router.post(m_shell, ShellRestartAdbd{i_serial, i_user, i_ticket});
}

std::vector<ShellEvent> ShellService::drain() {
  const std::lock_guard lock(m_mutex);
  return std::exchange(m_events, {});
}

void ShellService::publish() {
  bool wake = false;
  for (ShellNews& news : m_news.drain()) {
    std::visit(mvu::Overloaded{
                   [&](ShellEvent& i_event) {
                     const std::lock_guard lock(m_mutex);
                     m_events.push_back(std::move(i_event));
                     wake = true;
                   },
                   [&](const ShellOutput& i_output) {
                     const PushResult pushed = m_feed.push(
                         i_output.ticket, std::span(i_output.bytes));
                     wake = wake || pushed.wasEmpty;
                   },
               },
               news);
  }
  if (wake) {
    m_wake();
  }
}

}  // namespace iv::terminal
