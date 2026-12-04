#pragma once

#include <cstddef>
#include <cstdint>
#include <expected>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>

#include "iv/base/Error.h"
#include "iv/logcat/engine/Looper.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/LiveSource.h"
#include "iv/ports/TempFile.h"

namespace iv::logcat {

// Writes the log of a device to a file, on a thread of its own, and tells the
// looper: IngestStarted once the log is open, CaptureGrew as the file grows,
// and IngestEnded last, whatever happens.
//
// Only whole lines are written, but for a last one without its end. What has
// arrived is written at once, and then at most every 100 ms, or when 1 MB is
// waiting.
class IngestThread {
 public:
  // Starts at once. i_devices must outlive this object.
  IngestThread(const uint64_t i_capture, std::string i_serial,
               ports::DeviceService& i_devices,
               std::unique_ptr<ports::TempFile> i_file,
               std::shared_ptr<Looper> i_looper);
  IngestThread(const IngestThread&) = delete;
  IngestThread& operator=(const IngestThread&) = delete;
  // Cancels and waits for the thread, which may still be opening the log.
  ~IngestThread();

  uint64_t capture() const;

  // Asks it to stop, without waiting. Any thread may call it.
  void cancel();

 private:
  void run() noexcept;

  // The whole work. Returns why it ended, if it was not asked to.
  std::optional<base::Error> ingest();

  // Writes what the source gives until it ends.
  std::optional<base::Error> follow(ports::LiveSource& o_source);

  // Appends to the file and tells the looper.
  std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes);

  bool isCancelled();

  uint64_t m_capture;
  std::string m_serial;
  ports::DeviceService& m_devices;
  std::unique_ptr<ports::TempFile> m_file;  // let go when the thread ends
  std::shared_ptr<Looper> m_looper;
  uint64_t m_size = 0U;  // bytes written

  std::mutex m_mutex;
  ports::LiveSource* m_source = nullptr;  // what cancel has to wake
  bool m_cancelled = false;

  std::jthread m_thread;  // last, so that it ends before what it uses
};

}  // namespace iv::logcat
