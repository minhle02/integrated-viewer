#pragma once

#include <cstdint>

#include "UnitSource.h"
#include "iv/ports/GrowingFiles.h"

namespace iv::logcat {

// What there is to do about a capture's file now.
enum CaptureStep : uint8_t {
  CAPTURE_STEP_READ = 0,  // there is more to read
  CAPTURE_STEP_WAIT,      // all of it is read, and it may still grow
  CAPTURE_STEP_DONE,      // it has ended, and all of it is read
  CAPTURE_STEP_MAX,
};

// How far a capture goes, and how far it has been read.
class CaptureTail {
 public:
  // i_extent is how far the capture goes as the load begins.
  explicit CaptureTail(const ports::FileExtent& i_extent);

  // The capture goes further now, or has ended.
  void grow(const ports::FileExtent& i_extent) { m_extent = i_extent; }

  CaptureStep step() const;

  // Tells the reader how far it may read, before it does.
  void extend(UnitSource& o_reader);

  // The reader has given all it was told of.
  void drained();

  // The capture cannot be read: it gives nothing more.
  void failed() { m_catchUpSize = 0U; }

  // Whether i_addedSize bytes are fewer than there were when the load began.
  bool isCatchingUp(const uint64_t i_addedSize) const {
    return i_addedSize < m_catchUpSize;
  }

 private:
  ports::FileExtent m_extent;
  uint64_t m_catchUpSize;       // its size when the load began
  uint64_t m_askedSize = 0U;    // as the reader was last told
  uint64_t m_drainedSize = 0U;  // all of it up to here has been read
  bool m_askedEnded = false;    // the reader was told it ended
  bool m_drainedEnded = false;  // and has read all of it since
};

}  // namespace iv::logcat
