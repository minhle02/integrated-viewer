#include "iv/logcat/engine/Session.h"

#include <exception>
#include <utility>
#include <variant>

namespace iv::logcat {

Session::Session(const Ports i_ports, std::shared_ptr<Looper> i_looper,
                 const SessionSettings& i_settings,
                 std::function<void()> i_wake)
    : m_ports(i_ports),
      m_looper(std::move(i_looper)),
      m_settings(i_settings),
      m_outbox(std::move(i_wake)),
      m_filters(std::make_shared<const FilterSet>()),
      m_run(std::make_shared<Run>(m_runNumber, m_paths, m_filters, m_ports,
                                  m_looper, m_outbox, m_settings)) {}

// Waiting messages hold runs, and runs hold the looper. Quitting frees them.
Session::~Session() { m_looper->quit(); }

void Session::handle(Message i_message) noexcept {
  try {
    std::shared_ptr<Run> run;  // the run a result carries
    try {
      if (auto* const result = std::get_if<WorkerResult>(&i_message)) {
        std::visit(
            [&run](auto& i_result) {
              run = i_result.run;
              run->on(std::move(i_result));
            },
            *result);
      } else {
        handleRequest(std::move(std::get<Request>(i_message)));
      }
    } catch (const std::exception& error) {
      // A request is about the current run.
      (run ? run : m_run)->fail({base::ERROR_CODE_UNKNOWN, error.what()});
    }
  } catch (...) {
    std::terminate();  // the failure itself cannot be reported
  }
}

std::vector<Event> Session::drain() { return m_outbox.drain(); }

void Session::handleRequest(Request i_request) {
  if (auto* const openFiles = std::get_if<OpenFiles>(&i_request)) {
    m_paths = std::move(openFiles->paths);
    reload();
  } else if (std::holds_alternative<CloseSession>(i_request)) {
    m_paths.clear();
    reload();
  } else if (auto* const set = std::get_if<SetFilters>(&i_request)) {
    m_filters = std::make_shared<const FilterSet>(std::move(set->filters));
    // With nothing open, they are only kept for the next load.
    if (!m_paths.empty()) {
      reload();
    }
  } else {
    m_run->fetch(std::get<FetchRows>(i_request));
  }
}

void Session::reload() {
  auto next = std::make_shared<Run>(++m_runNumber, m_paths, m_filters, m_ports,
                                    m_looper, m_outbox, m_settings);
  m_run->detach();
  m_run = std::move(next);
  m_run->start();
}

}  // namespace iv::logcat
