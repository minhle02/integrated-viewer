#include "iv/logcat/app/ScanGate.h"

#include <utility>
#include <variant>

namespace iv::logcat {

ScanGate::ScanGate(Engine& i_engine) : m_engine(i_engine) {}

std::expected<void, RequestError> ScanGate::post(Request i_request) {
  return m_engine.post(std::move(i_request));
}

std::vector<Event> ScanGate::drain() {
  std::vector<Event> events = m_engine.drain();
  std::vector<ScanDone> answers;
  std::erase_if(events, [this, &answers](Event& i_event) {
    if (const auto* const load = std::get_if<LoadProgress>(&i_event)) {
      m_loaded = {load->run, load->lineCount};
    }
    auto* const done = std::get_if<ScanDone>(&i_event);
    if (done != nullptr) {
      answers.push_back(std::move(*done));
    }
    return done != nullptr;
  });
  for (ScanDone& answer : answers) {
    // Taken out first, as the call may ask or forget.
    if (const auto asked = m_asked.extract(answer.ticket); !asked.empty()) {
      asked.mapped()(std::move(answer));
    }
  }
  return events;
}

std::expected<uint64_t, RequestError> ScanGate::count(CountLinesByTag i_count,
                                                      Done i_done) {
  i_count.ticket = ++m_lastTicket;
  return ask(i_count, i_count.ticket, std::move(i_done));
}

std::expected<uint64_t, RequestError> ScanGate::find(FindLines i_find,
                                                     Done i_done) {
  const uint64_t ticket = ++m_lastTicket;
  i_find.ticket = ticket;
  return ask(std::move(i_find), ticket, std::move(i_done));
}

void ScanGate::forget(const uint64_t i_ticket) { m_asked.erase(i_ticket); }

std::expected<uint64_t, RequestError> ScanGate::ask(Request i_request,
                                                    const uint64_t i_ticket,
                                                    Done i_done) {
  if (auto posted = m_engine.post(std::move(i_request)); !posted) {
    return std::unexpected(std::move(posted.error()));
  }
  m_asked.emplace(i_ticket, std::move(i_done));
  return i_ticket;
}

}  // namespace iv::logcat
