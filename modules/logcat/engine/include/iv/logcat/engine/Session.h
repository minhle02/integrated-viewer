#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <vector>

#include "iv/logcat/core/Filter.h"
#include "iv/logcat/engine/Event.h"
#include "iv/logcat/engine/EventOutbox.h"
#include "iv/logcat/engine/Handler.h"
#include "iv/logcat/engine/Looper.h"
#include "iv/logcat/engine/Message.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/logcat/engine/Run.h"
#include "iv/logcat/engine/SessionSettings.h"

namespace iv::logcat {

// The engine of one view of the logs. It handles the messages of its looper,
// and everything but drain is called by whoever runs that looper.
class Session final : public Handler {
 public:
  // What i_ports refers to must outlive the session, and the tasks it posts.
  // i_wake is called when events are waiting. It must not throw.
  Session(const Ports i_ports, std::shared_ptr<Looper> i_looper,
          const SessionSettings& i_settings, std::function<void()> i_wake);
  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;
  // Quits the looper. Whatever runs the looper must have stopped.
  ~Session() override;

  void handle(Message i_message) noexcept override;

  // Takes the waiting events, oldest first. Any thread may call it.
  std::vector<Event> drain();

 private:
  void handleRequest(Request i_request);

  // Replaces the current run with a load of what is open, which may be
  // nothing, through the current filters.
  void reload();

  Ports m_ports;
  std::shared_ptr<Looper> m_looper;
  SessionSettings m_settings;
  EventOutbox m_outbox;
  uint64_t m_runNumber = 0U;
  std::vector<std::filesystem::path> m_paths;  // what is open
  // Shared with the tasks of a run, which compile their copies from it.
  std::shared_ptr<const FilterSet> m_filters;
  std::shared_ptr<Run> m_run;  // never null
};

}  // namespace iv::logcat
