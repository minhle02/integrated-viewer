#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "EventOutbox.h"
#include "GrowthFeed.h"
#include "Handler.h"
#include "LayerSet.h"
#include "LiveInput.h"
#include "Looper.h"
#include "Message.h"
#include "Run.h"
#include "iv/logcat/api/Event.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/engine/Ports.h"

namespace iv::logcat {

// The engine of one view of the logs. It handles the messages of its looper,
// and everything but drain is called by whoever runs that looper.
//
// What it shows is a list of files. One that is opened alone and is still being
// written is followed as it grows, until it ends.
class Session final : public Handler {
 public:
  // What i_ports refers to must outlive the session, and the tasks it posts.
  // i_wake is called when events are waiting. It must not throw.
  Session(const Ports i_ports, std::shared_ptr<Looper> i_looper,
          const EngineSettings& i_settings, std::function<void()> i_wake);
  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;
  // Quits the looper. Whatever runs the looper must have stopped.
  ~Session() override;

  void handle(Message i_message) noexcept override;

  // Takes the waiting events, oldest first. Any thread may call it.
  std::vector<Event> drain();

 private:
  void handleRequest(Request i_request);

  // Shows these files, which may be none, following one that grows.
  void open(std::vector<ports::FileRef> i_files);

  // Replaces the current run with a load of what is open, through the current
  // layers. The search does not go on to it.
  void reload();

  // Stops following, if a file is followed.
  void unfollow();

  void on(const FileGrew& i_input);
  void on(JournalPeriod i_input);
  void on(JournalLooked i_input);

  Ports m_ports;
  std::shared_ptr<Looper> m_looper;
  EngineSettings m_settings;
  EventOutbox m_outbox;
  uint64_t m_runNumber = 0U;
  std::vector<ports::FileRef> m_refs;  // what is open
  // Kept across runs, and shared with the tasks of a run, which compile their
  // copies from it.
  std::shared_ptr<const LayerSet> m_layers;
  std::shared_ptr<Run> m_run;  // never null

  uint64_t m_followNumber = 0U;
  // While the open file is followed: how far it goes, and who is told.
  std::optional<ports::FileExtent> m_extent;
  std::unique_ptr<GrowthFeed> m_feed;
};

}  // namespace iv::logcat
