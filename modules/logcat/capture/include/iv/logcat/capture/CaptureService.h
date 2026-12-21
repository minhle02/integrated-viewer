#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "iv/base/Error.h"
#include "iv/logcat/api/Streamer.h"
#include "iv/logcat/capture/IngestListener.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/GrowingFiles.h"
#include "iv/ports/TempFileStore.h"

namespace iv::logcat {

class IngestThread;

// Talks to the devices, and writes the log of one into a file of the captures,
// beside the engine: the app drives it, and an engine follows the file. A
// stream may join another capture of the store (see StartStream): it reads it
// through the store.
//
// The destructor waits for a log that is still being opened.
class CaptureService final : public Streamer,
                             public ports::GrowingFiles,
                             private ports::DeviceListener,
                             private IngestListener {
 public:
  // The devices and the store must outlive this object, and it what follows its
  // files. i_wake is called when events are waiting. It must not throw.
  CaptureService(ports::DeviceService& i_devices, ports::TempFileStore& i_store,
                 std::function<void()> i_wake);
  CaptureService(const CaptureService&) = delete;
  CaptureService& operator=(const CaptureService&) = delete;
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
    uint64_t number = 0U;  // from 1, one for each
    uint64_t ticket = 0U;
    ports::FileRef file;  // no path until it is made
    ports::FileExtent extent;
    JoinState join = JOIN_STATE_NONE;
    StreamStatus status = STREAM_STATUS_STARTING;  // as last reported
    bool asked = false;                            // followed once already
    ports::GrowthListener* follower = nullptr;
    std::unique_ptr<IngestThread> ingest;
  };

  void devicesChanged(const ports::DeviceSnapshot& i_snapshot) override;

  void made(const uint64_t i_capture,
            const std::filesystem::path& i_path) override;
  void started(const uint64_t i_capture) override;
  void joined(const uint64_t i_capture, const JoinState i_state) override;
  void grew(const uint64_t i_capture,
            const ports::FileExtent& i_extent) override;
  void ended(const uint64_t i_capture, const ports::FileExtent& i_extent,
             std::optional<base::Error> i_error) override;

  // The capture of that number, or nullptr. The lock is held.
  Capture* find(const uint64_t i_capture);
  // Adds how a capture is doing. The lock is held.
  void report(Capture& io_capture, const StreamStatus i_status,
              std::optional<base::Error> i_error = std::nullopt);

  ports::DeviceService& m_devices;
  ports::TempFileStore& m_store;
  std::function<void()> m_wake;

  std::mutex m_mutex;  // of all below
  std::vector<StreamEvent> m_events;
  // Those whose threads run, and the one asked for last. It is last.
  std::vector<Capture> m_captures;
  uint64_t m_number = 0U;
};

}  // namespace iv::logcat
