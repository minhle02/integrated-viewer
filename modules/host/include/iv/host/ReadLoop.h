#pragma once

#include <functional>
#include <optional>
#include <thread>

#include "iv/base/Error.h"
#include "iv/host/Frame.h"
#include "iv/host/FrameReader.h"
#include "iv/ports/PipeIn.h"

namespace iv::host {

// A thread that reads a pipe and hands on the frames in it, until the pipe
// ends. It does nothing else, so that the other side never waits for it.
class ReadLoop {
 public:
  // Called on the thread of the loop, once for each frame, in order. It must
  // not wait for a file, nor for a write that waits for this loop. It must not
  // throw.
  using OnFrame = std::function<void(Frame i_frame)>;
  // Called once, on that thread, after the last frame: with nothing when the
  // pipe closed, and with the error when a read failed or a frame was wrong. It
  // must not destroy the loop. It must not throw.
  using OnEnd = std::function<void(const std::optional<base::Error>& i_why)>;

  // i_in must outlive this object. The loop starts at once.
  ReadLoop(ports::PipeIn& i_in, OnFrame i_onFrame, OnEnd i_onEnd,
           uint32_t i_maxPayload = MAX_FRAME_BYTES);
  ReadLoop(const ReadLoop&) = delete;
  ReadLoop& operator=(const ReadLoop&) = delete;

  // Waits for the thread, which ends with the pipe: a read that waits cannot be
  // stopped from here, so the owner closes the pipe first, or has its other
  // end closed.
  ~ReadLoop();

 private:
  void run();

  ports::PipeIn& m_in;
  OnFrame m_onFrame;
  OnEnd m_onEnd;
  FrameReader m_reader;
  std::thread m_thread;  // last: it starts using the rest
};

}  // namespace iv::host
