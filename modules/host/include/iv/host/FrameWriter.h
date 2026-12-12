#pragma once

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <functional>
#include <mutex>
#include <span>
#include <thread>
#include <vector>

#include "iv/base/Error.h"
#include "iv/host/Frame.h"
#include "iv/host/LogWire.h"
#include "iv/ports/PipeOut.h"

namespace iv::host {

struct FrameWriterLimits {
  size_t logCapacity = 1024U;  // log records that may wait for the pipe
  uint32_t maxPayload = MAX_FRAME_BYTES;
};

// The one writer of a pipe: a thread that writes the frames that other threads
// queue. No call here waits for the pipe. Any thread may call it.
class FrameWriter {
 public:
  // Called once, on the writer's thread, when a write has failed. After that
  // everything sent is dropped. It must not throw.
  using OnBroken = std::function<void(const base::Error& i_why)>;

  // i_out must outlive this object. The thread starts at once.
  FrameWriter(ports::PipeOut& i_out, OnBroken i_onBroken,
              FrameWriterLimits i_limits = {});
  FrameWriter(const FrameWriter&) = delete;
  FrameWriter& operator=(const FrameWriter&) = delete;

  // The same as finish.
  ~FrameWriter();

  // Queues a frame. False, and nothing queued, if the payload is more than a
  // frame may hold, or the writer is broken or finished.
  bool send(FrameKind i_kind, std::vector<std::byte> i_payload);

  // Queues a log record, or drops it, if as many as the capacity wait. A drop
  // is counted, and the next record that is queued says how many.
  void sendLog(LogRecord i_record);

  // Writes what is queued, then stops the thread. Later sends are refused. Call
  // it from one thread, not from OnBroken.
  void finish();

 private:
  void run();

  // Writes one frame. If that fails, drops what is queued, calls OnBroken and
  // returns false.
  bool write(uint8_t i_kind, std::span<const std::byte> i_payload);

  ports::PipeOut& m_out;
  OnBroken m_onBroken;
  FrameWriterLimits m_limits;
  std::mutex m_mutex;
  std::condition_variable m_wake;
  std::deque<Frame> m_frames;
  std::deque<LogRecord> m_logs;
  uint32_t m_dropped = 0U;  // since the last record that was queued
  bool m_finishing = false;
  bool m_broken = false;
  std::thread m_thread;  // last: it starts using the rest
};

}  // namespace iv::host
