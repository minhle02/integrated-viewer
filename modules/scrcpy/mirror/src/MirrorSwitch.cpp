#include "iv/scrcpy/mirror/MirrorSwitch.h"

#include <iterator>
#include <utility>

#include "iv/base/Error.h"

namespace iv::scrcpy {
namespace {

constexpr const char* MISSING = "The mirror source is missing.";

}  // namespace

MirrorSwitch::MirrorSwitch(Mirror& o_builtIn, Mirror* const o_shared,
                           std::function<bool()> i_usesShared,
                           std::function<void()> i_wake,
                           std::function<std::optional<std::string>()> i_fault)
    : m_builtIn(o_builtIn),
      m_shared(o_shared),
      m_usesShared(std::move(i_usesShared)),
      m_wake(std::move(i_wake)),
      m_fault(std::move(i_fault)) {}

void MirrorSwitch::start(const MirrorRequest& i_request) {
  auto picked = wanted();
  Mirror* const next = picked.value_or(nullptr);
  if (m_running != nullptr && m_running != next) {
    m_running->stop();
  }
  m_running = next;
  if (next == nullptr) {
    tell(Stopped{i_request.ticket, std::move(picked.error())});
    return;
  }
  next->start(i_request);
}

void MirrorSwitch::stop() {
  if (Mirror* const running = std::exchange(m_running, nullptr)) {
    running->stop();
  }
}

void MirrorSwitch::send(ControlMessage i_message) {
  if (m_running != nullptr) {
    m_running->send(std::move(i_message));
  }
}

void MirrorSwitch::listDisplays(const std::string& i_serial,
                                const uint64_t i_ticket) {
  auto from = wanted();
  if (!from) {
    tell(DisplaysListed{i_ticket, {}, std::move(from.error())});
    return;
  }
  (*from)->listDisplays(i_serial, i_ticket);
}

std::vector<MirrorEvent> MirrorSwitch::drain() {
  std::vector<MirrorEvent> out = std::exchange(m_events, {});
  for (Mirror* const mirror : {&m_builtIn, m_shared}) {
    if (mirror != nullptr) {
      std::vector<MirrorEvent> events = mirror->drain();
      out.insert(out.end(), std::make_move_iterator(events.begin()),
                 std::make_move_iterator(events.end()));
    }
  }
  return out;
}

std::expected<Mirror*, base::Error> MirrorSwitch::wanted() const {
  if (!m_usesShared()) {
    return &m_builtIn;
  }
  const auto fault = m_shared == nullptr ? std::optional<std::string>(MISSING)
                     : m_fault           ? m_fault()
                                         : std::nullopt;
  if (fault) {
    return std::unexpected(base::Error{base::ERROR_CODE_IO, *fault});
  }
  return m_shared;
}

void MirrorSwitch::tell(MirrorEvent i_event) {
  m_events.push_back(std::move(i_event));
  m_wake();
}

}  // namespace iv::scrcpy
