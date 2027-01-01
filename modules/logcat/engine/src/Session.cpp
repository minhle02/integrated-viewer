#include "Session.h"

#include <cstdio>
#include <exception>
#include <utility>
#include <variant>

#include "iv/base/Log.h"

namespace iv::logcat {

namespace {

void reportWorkerFailure(const std::exception& i_error) {
  IV_LOG_ERROR("worker result failed: {}", i_error.what());
}

}  // namespace

Session::Session(const Ports i_ports, std::shared_ptr<Looper> i_looper,
                 const EngineSettings& i_settings, std::function<void()> i_wake)
    : m_ports(i_ports),
      m_looper(std::move(i_looper)),
      m_settings(i_settings),
      m_outbox(std::move(i_wake)),
      m_layers(std::make_shared<const LayerSet>()),
      m_run(std::make_shared<Run>(m_runNumber, m_refs, m_layers, m_ports,
                                  m_looper, m_outbox, m_settings,
                                  std::nullopt)) {}

// Waiting messages hold runs, and runs hold the looper. Quitting frees them.
Session::~Session() {
  unfollow();
  m_looper->quit();
}

void Session::handle(Message i_message) noexcept {
  try {
    if (auto* const result = std::get_if<WorkerResult>(&i_message)) {
      std::visit(
          [](auto& i_result) {
            // Kept, as the result is moved from.
            const auto owner = i_result.owner;
            try {
              owner->on(std::move(i_result));
            } catch (const std::exception& error) {
              reportWorkerFailure(error);
              owner->fail({base::ERROR_CODE_UNKNOWN, error.what()});
            }
          },
          *result);
    } else if (auto* const input = std::get_if<LiveInput>(&i_message)) {
      try {
        std::visit([this](auto& i_one) { on(std::move(i_one)); }, *input);
      } catch (const std::exception& error) {
        IV_LOG_ERROR("live input failed: {}", error.what());
        m_run->fail({base::ERROR_CODE_UNKNOWN, error.what()});
      }
    } else {
      try {
        handleRequest(std::move(std::get<Request>(i_message)));
      } catch (const std::exception& error) {
        // A request is about the current run.
        IV_LOG_ERROR("request failed: {}", error.what());
        m_run->fail({base::ERROR_CODE_UNKNOWN, error.what()});
      }
    }
  } catch (...) {
    try {
      IV_LOG_FATAL("unrecoverable failure handling a message");
    } catch (...) {
      std::fputs("iv: unrecoverable failure handling a message\n", stderr);
    }
    std::terminate();  // the failure itself cannot be reported
  }
}

std::vector<Event> Session::drain() { return m_outbox.drain(); }

void Session::handleRequest(Request i_request) {
  if (auto* const openFiles = std::get_if<OpenFiles>(&i_request)) {
    open(std::move(openFiles->files));
  } else if (std::holds_alternative<CloseSession>(i_request)) {
    open({});
  } else if (auto* const set = std::get_if<SetLayer>(&i_request)) {
    // An empty layer covers every line, whatever was asked.
    const bool shown =
        set->extent == LAYER_EXTENT_SHOWN && !set->filters.empty();
    m_layers = LayerSets::with(
        *m_layers, set->layer, std::move(set->filters),
        shown ? std::optional<uint64_t>(m_run->shownBlocks()) : std::nullopt);
    m_run->setLayer(m_layers);
  } else if (const auto* const copy = std::get_if<FetchCopy>(&i_request)) {
    m_run->copy(*copy);
  } else if (auto* const count = std::get_if<CountLinesByTag>(&i_request)) {
    m_run->scan(*count);
  } else if (auto* const find = std::get_if<FindLines>(&i_request)) {
    m_run->scan(std::move(*find));
  } else if (const auto* const days = std::get_if<ListDays>(&i_request)) {
    m_run->listDays(*days);
  } else {
    m_run->fetch(std::get<FetchRows>(i_request));
  }
}

void Session::open(std::vector<ports::FileRef> i_files) {
  unfollow();
  m_refs = std::move(i_files);
  if (m_ports.growing != nullptr && m_refs.size() == 1U) {
    auto feed = std::make_unique<GrowthFeed>(m_looper, ++m_followNumber);
    m_extent = m_ports.growing->follow(m_refs.front(), *feed);
    if (m_extent) {
      m_feed = std::move(feed);
    }
  }
  reload();
}

void Session::reload() {
  IV_LOG_INFO("reloading run {}", m_runNumber + 1U);
  m_layers = LayerSets::forNewLoad(*m_layers);
  auto next = std::make_shared<Run>(++m_runNumber, m_refs, m_layers, m_ports,
                                    m_looper, m_outbox, m_settings, m_extent);
  m_run->detach();
  m_run = std::move(next);
  m_run->start();
}

void Session::unfollow() {
  if (m_feed) {
    m_ports.growing->unfollow(*m_feed);
    m_feed.reset();
  }
  m_extent.reset();
}

// Of a file that is no longer followed, it is dropped.
void Session::on(const FileGrew& i_input) {
  if (m_extent && i_input.follow == m_followNumber) {
    m_extent = i_input.extent;
    m_run->grow(*m_extent);
  }
}

// Of a run that was replaced, it is dropped.
void Session::on(JournalPeriod i_input) {
  if (m_run->number() == i_input.run) {
    m_run->on(i_input);
  }
}

void Session::on(JournalLooked i_input) {
  if (m_run->number() == i_input.run) {
    m_run->on(std::move(i_input));
  }
}

}  // namespace iv::logcat
