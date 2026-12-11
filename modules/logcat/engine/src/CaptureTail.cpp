#include "CaptureTail.h"

namespace iv::logcat {

CaptureTail::CaptureTail(const ports::FileExtent& i_extent)
    : m_extent(i_extent), m_catchUpSize(i_extent.size) {}

CaptureStep CaptureTail::step() const {
  // Once it has ended the reader is told so, and reads once more, as what was
  // its open tail is whole then.
  if (m_drainedSize != m_extent.size || (m_extent.ended && !m_drainedEnded)) {
    return CAPTURE_STEP_READ;
  }
  return m_extent.ended ? CAPTURE_STEP_DONE : CAPTURE_STEP_WAIT;
}

void CaptureTail::extend(UnitSource& o_reader) {
  m_askedSize = m_extent.size;
  o_reader.extendTo(m_askedSize);
  if (m_extent.ended) {
    o_reader.end();
    m_askedEnded = true;
  }
}

void CaptureTail::drained() {
  m_drainedSize = m_askedSize;
  m_drainedEnded = m_askedEnded;
}

}  // namespace iv::logcat
