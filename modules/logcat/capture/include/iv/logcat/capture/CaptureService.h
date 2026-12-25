#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <vector>

#include "iv/base/Error.h"
#include "iv/io/DeviceFeature.h"
#include "iv/io/Outbox.h"
#include "iv/io/Router.h"
#include "iv/logcat/api/Streamer.h"
#include "iv/logcat/capture/IngestUpdate.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/GrowingFiles.h"
#include "iv/ports/TempFileStore.h"

namespace iv::logcat {

// Talks to the devices, and writes the log of one into a file of the captures,
// beside the engine: the app drives it, and an engine follows the file. A
// stream may join another capture of the store (see StartStream): it reads it
// through the store.
//
// The streams are written by an IngestUpdate on the device loop. What it says
// comes on the loop's thread.
class CaptureService final : public Streamer,
                             public ports::GrowingFiles,
                             private ports::DeviceListener {
 public:
  // How long the adb server may take to open a log.
  static constexpr std::chrono::milliseconds REPLY_PATIENCE{10000};

  // Adds the ingest to the router: before the loop starts, or on the loop's
  // thread. The loop must stop before this object ends. The devices and the
  // store must outlive this object, and this object must outlive what follows
  // its files. i_wake is called when events are waiting. It must not throw.
  CaptureService(io::Router& o_router, ports::DeviceService& i_devices,
                 ports::TempFileStore& i_store, std::function<void()> i_wake);
  CaptureService(const CaptureService&) = delete;
  CaptureService& operator=(const CaptureService&) = delete;
  CaptureService(CaptureService&&) = delete;
  CaptureService& operator=(CaptureService&&) = delete;
  ~CaptureService() override;

  void start(const StartStream& i_start) override;
  void stop() override;
  void retry() override;
  std::vector<StreamEvent> drain() override;

  std::optional<ports::FileExtent> follow(
      const ports::FileRef& i_file, ports::GrowthListener& i_listener) override;
  void unfollow(ports::GrowthListener& i_listener) override;

 private:
  // One stream, and its file.
  struct Capture {
    uint32_t number = 0U;  // from 1, one for each
    uint64_t ticket = 0U;
    ports::FileRef file;  // no path until it is made
    ports::FileExtent extent;
    JoinState join = JOIN_STATE_NONE;
    StreamStatus status = STREAM_STATUS_STARTING;  // as last reported
    bool asked = false;                            // followed once already
    ports::GrowthListener* follower = nullptr;
  };

  void devicesChanged(const ports::DeviceSnapshot& i_snapshot) override;

  // Takes the news of the ingest. On the loop's thread.
  void publish();
  // Each says whether the app should be woken. The lock is held.
  bool made(const IngestMade& i_made);
  bool started(const IngestStarted& i_started);
  bool joined(const IngestJoined& i_joined);
  bool grew(const IngestGrew& i_grew);
  bool ended(IngestEnded& o_ended);

  // The capture of that number, or nullptr. The lock is held.
  Capture* find(uint32_t i_capture);
  // Adds how a capture is doing. The lock is held.
  void report(Capture& o_capture, StreamStatus i_status,
              std::optional<base::Error> i_error = std::nullopt);

  io::Router& m_router;
  ports::DeviceService& m_devices;
  std::function<void()> m_wake;

  std::mutex m_mutex;  // of all below
  std::vector<StreamEvent> m_events;
  // Those that have not ended, and the one asked for last. It is last.
  std::vector<Capture> m_captures;
  uint32_t m_number = 0U;

  io::Outbox<IngestNews> m_news;
  io::FeatureHandle<IngestUpdate> m_ingest;
};

}  // namespace iv::logcat
