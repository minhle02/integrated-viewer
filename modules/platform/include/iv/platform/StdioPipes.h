#pragma once

#include <atomic>
#include <cstddef>
#include <expected>
#include <memory>
#include <span>

#include "iv/base/Error.h"
#include "iv/ports/PipeIn.h"
#include "iv/ports/PipeOut.h"

namespace iv::platform {

#ifdef _WIN32
using StdioHandle = void*;
#else
using StdioHandle = int;
#endif

struct StdioHandles {
  StdioHandle in;
  StdioHandle out;
};

// The two ends of a program's pipes to its host: bytes in from stdin, bytes out
// to stdout. Not for the web.
class StdioPipes final : public ports::PipeIn, public ports::PipeOut {
 public:
  // Takes the program's stdin and stdout for itself, and must be called once,
  // before anything else uses them. It moves them out of the way of the rest of
  // the program: stdout becomes stderr, so that a stray print cannot come
  // between frames, and stdin becomes empty, so that a program it starts cannot
  // steal bytes. The moved ones are not inherited by such a program. A write to
  // a pipe that is closed fails, and does not kill the program.
  static std::expected<std::unique_ptr<StdioPipes>, base::Error> takeOver();

  // The pipes of the given handles, which stay the caller's: it closes them
  // after this object. For a test.
  explicit StdioPipes(StdioHandles i_handles);
  StdioPipes(const StdioPipes&) = delete;
  StdioPipes& operator=(const StdioPipes&) = delete;
  ~StdioPipes() override;

  // Retries after a signal. 0 is the end of the pipe.
  std::expected<size_t, base::Error> read(
      std::span<std::byte> o_buffer) override;

  // A read that waits is woken, and every read after it gives 0.
  void cancel() override;

  // Goes on after a short write, until all is written.
  std::expected<void, base::Error> write(
      std::span<const std::byte> i_bytes) override;

 private:
  // Whether what cancel needs could be made.
  bool canCancel() const;

  StdioHandles m_handles;
#ifndef _WIN32
  StdioHandle m_wakeRead = -1;  // a pipe of its own, which cancel writes to
  StdioHandle m_wakeWrite = -1;
#endif
  std::atomic<bool> m_cancelled{false};
  bool m_owns = false;  // the handles were moved by takeOver: closed at the end
};

}  // namespace iv::platform
