#include "iv/scrcpy/mirror/MirrorSwitch.h"

#include <iterator>
#include <utility>

#include "iv/base/Error.h"

namespace iv::scrcpy {
namespace {

base::Error missing() {
  return {base::ERROR_CODE_IO, "The mirror source is missing."};
}

}  // namespace

MirrorSwitch::MirrorSwitch(Mirror& o_builtIn, Mirror* const o_shared,
                           std::function<bool()> i_usesShared,
                           std::function<void()> i_wake)
    : m_builtIn(o_builtIn),
      m_shared(o_shared),
      m_usesShared(std::move(i_usesShared)),
      m_wake(std::move(i_wake)) {}

void MirrorSwitch::start(const MirrorRequest& i_request) {
  Mirror* const next = wanted();
  if (m_running != nullptr && m_running != next) {
    m_running->stop();
  }
  m_running = next;
  if (next == nullptr) {
    tell(Stopped{i_request.ticket, missing()});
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
  Mirror* const from = wanted();
  if (from == nullptr) {
    tell(DisplaysListed{i_ticket, {}, missing()});
    return;
  }
  from->listDisplays(i_serial, i_ticket);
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

Mirror* MirrorSwitch::wanted() const {
  return m_usesShared() ? m_shared : &m_builtIn;
}

void MirrorSwitch::tell(MirrorEvent i_event) {
  m_events.push_back(std::move(i_event));
  m_wake();
}

}  // namespace iv::scrcpy
