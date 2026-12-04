#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "iv/logcat/core/Filter.h"
#include "iv/logcat/engine/CaptureExtent.h"
#include "iv/logcat/engine/DeviceFeed.h"
#include "iv/logcat/engine/Event.h"
#include "iv/logcat/engine/EventOutbox.h"
#include "iv/logcat/engine/Handler.h"
#include "iv/logcat/engine/IngestThread.h"
#include "iv/logcat/engine/LiveInput.h"
#include "iv/logcat/engine/Looper.h"
#include "iv/logcat/engine/Message.h"
#include "iv/logcat/engine/Ports.h"
#include "iv/logcat/engine/Run.h"
#include "iv/logcat/engine/SessionSettings.h"

namespace iv::logcat {

// The engine of one view of the logs. It handles the messages of its looper,
// and everything but drain is called by whoever runs that looper.
//
// What it shows is either a list of files or a capture: the log of a device,
// written to a temporary file by a thread of its own while it is read here.
class Session final : public Handler {
 public:
  // What i_ports refers to must outlive the session, and the tasks it posts.
  // i_wake is called when events are waiting. It must not throw.
  Session(const Ports i_ports, std::shared_ptr<Looper> i_looper,
          const SessionSettings& i_settings, std::function<void()> i_wake);
  Session(const Session&) = delete;
  Session& operator=(const Session&) = delete;
  // Quits the looper and ends the stream. Whatever runs the looper must have
  // stopped. It waits for a log that is still being opened.
  ~Session() override;

  void handle(Message i_message) noexcept override;

  // Takes the waiting events, oldest first. Any thread may call it.
  std::vector<Event> drain();

 private:
  // A capture that is shown. It stays shown after its stream has ended.
  struct Capture {
    uint64_t number = 0U;  // from 1, one for each
    uint64_t run = 0U;     // the load it began with
    std::filesystem::path path;
    CaptureExtent extent;
    std::unique_ptr<IngestThread> ingest;
  };

  void handleRequest(Request i_request);

  // Replaces the current run with a load of what is open, which may be
  // nothing, through the current filters.
  void reload();

  void startStream(const std::string& i_serial);

  // Tells the capture's thread to stop, if it still runs.
  void stopStream();

  // Stops showing the capture, if one is shown. Its file stays.
  void closeCapture();

  void on(const IngestStarted& i_input);
  void on(const CaptureGrew& i_input);
  void on(IngestEnded i_input);
  void on(DevicesChanged i_input);

  // The capture of that number, if it is the one shown, or nullptr.
  Capture* shown(const uint64_t i_number);

  Ports m_ports;
  std::shared_ptr<Looper> m_looper;
  SessionSettings m_settings;
  EventOutbox m_outbox;
  uint64_t m_runNumber = 0U;
  std::vector<std::filesystem::path> m_paths;  // what is open
  // Shared with the tasks of a run, which compile their copies from it.
  std::shared_ptr<const FilterSet> m_filters;
  std::shared_ptr<Run> m_run;  // never null

  uint64_t m_captureNumber = 0U;
  std::optional<Capture> m_capture;
  // A stream was asked for and is what is shown, even if it could not begin. A
  // change of filters then starts a load, which the app counts on.
  bool m_streamed = false;
  // Threads of captures no longer shown, until each says it has ended.
  std::vector<std::unique_ptr<IngestThread>> m_ending;
  std::unique_ptr<DeviceFeed> m_deviceFeed;  // while the devices are watched
};

}  // namespace iv::logcat
