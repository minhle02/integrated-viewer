#include "iv/bridge/EngineSwitch.h"

#include <algorithm>
#include <iterator>
#include <utility>
#include <variant>

#include "iv/base/Log.h"
#include "iv/logcat/api/RequestCheck.h"
#include "iv/ports/FileRef.h"

namespace iv::bridge {
namespace {

bool isOfHost(const ports::FileRef& i_file) {
  return i_file.volume == ports::VOLUME_ID_HOST;
}

// An open starts the time and search layers empty, in every engine.
bool outlivesOpen(const logcat::Layer i_layer) {
  return i_layer != logcat::LAYER_TIME && i_layer != logcat::LAYER_SEARCH;
}

// The ticket of a scan, which waits for one ScanDone.
std::optional<uint64_t> scanOf(const logcat::Request& i_request) {
  if (const auto* const count =
          std::get_if<logcat::CountLinesByTag>(&i_request)) {
    return count->ticket;
  }
  if (const auto* const find = std::get_if<logcat::FindLines>(&i_request)) {
    return find->ticket;
  }
  return std::nullopt;
}

uint64_t& runOf(logcat::Event& o_event) {
  return std::visit([](auto& o_one) -> uint64_t& { return o_one.run; },
                    o_event);
}

}  // namespace

EngineSwitch::EngineSwitch(logcat::Engine& i_local,
                           std::function<void()> i_wake)
    : m_local(&i_local),
      m_active(&i_local),
      m_loads{{&i_local, 0U}},
      m_wake(std::move(i_wake)) {}

void EngineSwitch::setRemote(logcat::Engine& i_remote) {
  m_remote = &i_remote;
  m_loads.try_emplace(&i_remote, 0U);
}

void EngineSwitch::removeRemote(logcat::Engine& i_remote,
                                const std::string& i_why) {
  if (m_active == &i_remote) {
    take(m_own);
  }
  m_loads.erase(&i_remote);
  if (m_remote == &i_remote) {
    m_remote = nullptr;
  }
  if (m_active == &i_remote) {
    m_active = nullptr;
    endScans(i_why);
    fail({base::ERROR_CODE_IO, i_why});
  }
}

std::expected<void, logcat::RequestError> EngineSwitch::post(
    logcat::Request i_request) {
  if (auto checked = logcat::RequestCheck::check(i_request); !checked) {
    return checked;
  }
  if (std::holds_alternative<logcat::OpenFiles>(i_request) ||
      std::holds_alternative<logcat::CloseSession>(i_request)) {
    return start(std::move(i_request));
  }
  if (const auto* const set = std::get_if<logcat::SetLayer>(&i_request);
      set != nullptr && outlivesOpen(set->layer)) {
    m_layers.at(set->layer) = *set;
  }
  const std::optional<uint64_t> scan = scanOf(i_request);
  if (m_active == nullptr) {
    if (scan) {
      endScan(*scan, "the engine of the log is gone");
    }
    return {};
  }
  auto posted = m_active->post(std::move(i_request));
  if (!posted && m_active != m_local) {
    // It takes what passes the check until its connection is lost, and tells
    // of that with an event.
    endScans(posted.error().error.message);
    if (scan) {
      endScan(*scan, posted.error().error.message);
    }
    return {};
  }
  if (posted && scan) {
    m_scans.insert(*scan);
  }
  return posted;
}

std::expected<void, logcat::RequestError> EngineSwitch::start(
    logcat::Request i_request) {
  const auto* const open = std::get_if<logcat::OpenFiles>(&i_request);
  const bool remote = open != nullptr && isOfHost(open->files.front());
  if (open != nullptr &&
      std::ranges::any_of(open->files, [remote](const ports::FileRef& i_file) {
        return isOfHost(i_file) != remote;
      })) {
    return std::unexpected(logcat::RequestError{
        std::nullopt,
        {base::ERROR_CODE_INVALID_ARGUMENT,
         "files of a host cannot be opened together with others"}});
  }
  // Before the new load is counted: they are of the one that it replaces.
  endScans("another log was opened");
  ++m_run;
  logcat::Engine* const target = remote ? m_remote : m_local;
  if (target == nullptr) {
    closeActive();
    m_active = nullptr;
    fail({base::ERROR_CODE_IO, "no remote engine is connected"});
    return {};
  }
  if (target != m_active) {
    change(*target);
  }
  ++m_loads.at(target);
  auto posted = target->post(std::move(i_request));
  if (!posted && remote) {
    fail(std::move(posted.error().error));
    return {};
  }
  return posted;
}

void EngineSwitch::change(logcat::Engine& i_target) {
  closeActive();
  for (const std::optional<logcat::SetLayer>& layer : m_layers) {
    if (layer) {
      // One that is refused here is refused for a lost connection, and so is
      // the open that follows, which tells of it.
      if (const auto posted = i_target.post(*layer); !posted) {
        IV_LOG_WARNING("the filters did not reach the engine: {}",
                       posted.error().error.message);
      }
    }
  }
  m_active = &i_target;
}

void EngineSwitch::closeActive() {
  if (m_active != nullptr) {
    ++m_loads.at(m_active);
    if (const auto posted = m_active->post(logcat::CloseSession{}); !posted) {
      IV_LOG_WARNING("the engine before did not close its log: {}",
                     posted.error().error.message);
    }
  }
}

std::vector<logcat::Event> EngineSwitch::drain() {
  // First what the engine gave: an event of the switch may say that it is gone.
  std::vector<logcat::Event> events;
  for (const auto& [engine, loads] : m_loads) {
    if (engine == m_active) {
      take(events);
    } else {
      engine->drain();  // of a log that is not open any more
    }
  }
  events.insert(events.end(), std::make_move_iterator(m_own.begin()),
                std::make_move_iterator(m_own.end()));
  m_own.clear();
  return events;
}

void EngineSwitch::take(std::vector<logcat::Event>& o_events) {
  const uint64_t loads = m_loads.at(m_active);
  for (logcat::Event& event : m_active->drain()) {
    uint64_t& run = runOf(event);
    if (run < loads) {
      continue;
    }
    run += m_run - loads;
    if (const auto* const done = std::get_if<logcat::ScanDone>(&event)) {
      m_scans.erase(done->ticket);
    }
    o_events.push_back(std::move(event));
  }
}

void EngineSwitch::endScans(const std::string& i_why) {
  for (const uint64_t ticket : std::exchange(m_scans, {})) {
    endScan(ticket, i_why);
  }
}

void EngineSwitch::endScan(const uint64_t i_ticket, const std::string& i_why) {
  logcat::ScanDone done;
  done.run = m_run;
  done.ticket = i_ticket;
  done.error = base::Error{base::ERROR_CODE_IO, i_why};
  m_own.emplace_back(std::move(done));
  m_wake();
}

void EngineSwitch::fail(base::Error i_error) {
  m_own.emplace_back(
      logcat::EngineError{m_run, std::nullopt, std::move(i_error)});
  m_wake();
}

}  // namespace iv::bridge
