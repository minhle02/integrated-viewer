#include "iv/bridge/RpcBridge.h"

#include <optional>
#include <utility>
#include <variant>

#include "iv/logcat/api/RequestCheck.h"
#include "iv/logcat/wire/Wire.h"

namespace iv::bridge {
namespace {

// Whether the engine starts a load for the request, which it numbers.
bool startsLoad(const logcat::Request& i_request) {
  return std::holds_alternative<logcat::OpenFiles>(i_request) ||
         std::holds_alternative<logcat::CloseSession>(i_request);
}

base::Error lost(const std::string& i_why) {
  return {base::ERROR_CODE_IO,
          "the connection to the engine was lost: " + i_why};
}

}  // namespace

RpcBridge::RpcBridge(ports::ByteLink& i_link, std::function<void()> i_wake)
    : m_link(i_link), m_wake(std::move(i_wake)) {}

std::expected<void, logcat::RequestError> RpcBridge::post(
    logcat::Request i_request) {
  if (auto checked = logcat::RequestCheck::check(i_request); !checked) {
    return checked;
  }
  {
    const std::scoped_lock lock(m_mutex);
    if (m_lostWhy) {
      return std::unexpected(
          logcat::RequestError{std::nullopt, lost("it is closed")});
    }
    if (startsLoad(i_request)) {
      ++m_run;
    }
  }
  // Without the lock: a link may hand an answer back before it returns.
  m_link.send(logcat::Wire::encode(i_request));
  return {};
}

std::vector<logcat::Event> RpcBridge::drain() {
  const std::scoped_lock lock(m_mutex);
  return std::exchange(m_events, {});
}

void RpcBridge::received(const std::span<const std::byte> i_message) {
  auto events = logcat::Wire::decodeEvents(i_message);
  {
    const std::scoped_lock lock(m_mutex);
    if (m_lostWhy) {
      return;
    }
    if (events) {
      m_events.insert(m_events.end(), std::make_move_iterator(events->begin()),
                      std::make_move_iterator(events->end()));
    } else if (auto refused = logcat::Wire::decodeRequestError(i_message)) {
      // A request the engine refused, though it passed the check here: one of
      // a newer engine's, or of a host's own.
      m_events.emplace_back(
          logcat::EngineError{m_run, std::nullopt, std::move(refused->error)});
    } else {
      close("the engine sent what is not a message: " + events.error().message);
    }
  }
  m_wake();
}

void RpcBridge::closed(const std::string& i_why) {
  {
    const std::scoped_lock lock(m_mutex);
    if (m_lostWhy) {
      return;
    }
    close(i_why);
  }
  m_wake();
}

std::optional<std::string> RpcBridge::lostWhy() const {
  const std::scoped_lock lock(m_mutex);
  return m_lostWhy;
}

void RpcBridge::close(const std::string& i_why) {
  m_lostWhy = i_why;
  m_events.emplace_back(logcat::EngineError{m_run, std::nullopt, lost(i_why)});
}

}  // namespace iv::bridge
