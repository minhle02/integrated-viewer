#pragma once

#include <atomic>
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
#include "iv/logcat/capture/IngestListener.h"
#include "iv/logcat/core/LineAssembler.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/FileRef.h"
#include "iv/ports/LiveSource.h"
#include "iv/ports/TempFile.h"
#include "iv/ports/TempFileStore.h"

namespace iv::logcat {

// Writes the log of a device to a new file, on a thread of its own, and tells
// the listener: made once there is a file, started once the log is open, grew
// as the file does, and ended last, whatever happens. The file is made by the
// thread, as a browser's store may not be used from the page's main thread.
//
// Only whole lines are written, but for a last one without its end. What has
// arrived is written at once, and then at most every 100 ms, or when 1 MB is
// waiting.
//
// A stream that joins another capture, which another window may still write,
// first holds its lines. It waits up to 2 s for its first line, a divider
// aside, to show in that capture. It copies the capture up to that line, or
// all its whole lines if the line never shows. Then it writes what it holds,
// from that line, and goes on as any stream.
class IngestThread {
 public:
  // Starts at once. What it is given must outlive this object.
  IngestThread(const uint64_t i_capture, std::string i_serial,
               std::optional<ports::FileRef> i_join,
               ports::DeviceService& i_devices, ports::TempFileStore& i_store,
               IngestListener& i_listener);
  IngestThread(const IngestThread&) = delete;
  IngestThread& operator=(const IngestThread&) = delete;
  // Cancels and waits for the thread, which may still be opening the log.
  ~IngestThread();

  // Asks it to stop, without waiting. Any thread may call it.
  void cancel();

 private:
  void run() noexcept;

  // The whole work. Returns why it ended, if it was not asked to.
  std::optional<base::Error> ingest();

  // Writes the other capture up to the stream's first line, then what is
  // held from that line on. Leaves in o_held only a line without its end.
  std::optional<base::Error> join(ports::LiveSource& o_source,
                                  const ports::FileRef& i_from,
                                  LineAssembler& o_held);

  // For a stream that joins another capture but never reads the device: the
  // other capture, copied whole, is all of it.
  std::optional<base::Error> joinAlone();

  // Where the stream's first line, i_line, starts in the other capture, or
  // nothing. Looks only at what it has not looked at yet: o_seen is how far
  // that is.
  std::optional<uint64_t> lookFor(const ports::FileRef& i_from,
                                  const std::span<const std::byte> i_line,
                                  uint64_t& o_seen);

  // Appends the first i_end bytes of the other capture, or all of its whole
  // lines if i_end is nothing. False if it could not be read, or not all of
  // it, as when it is gone; an error only if this capture cannot be written.
  std::expected<bool, base::Error> copy(const ports::FileRef& i_from,
                                        std::optional<uint64_t> i_end);

  // Writes what the source gives until it ends, after what i_assembler holds.
  std::optional<base::Error> follow(ports::LiveSource& o_source,
                                    LineAssembler i_assembler);

  // Appends to the file and tells the listener.
  std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes);

  bool isCancelled();

  uint64_t m_capture;
  std::string m_serial;
  std::optional<ports::FileRef> m_join;
  ports::DeviceService& m_devices;
  ports::TempFileStore& m_store;
  IngestListener& m_listener;
  std::unique_ptr<ports::TempFile> m_file;  // let go when the thread ends
  uint64_t m_size = 0U;                     // bytes written

  std::mutex m_mutex;
  ports::LiveSource* m_source = nullptr;  // what cancel has to wake
  bool m_cancelled = false;

  std::jthread m_thread;  // last, so that it ends before what it uses
};

}  // namespace iv::logcat
