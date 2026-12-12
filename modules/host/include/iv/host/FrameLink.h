#pragma once

#include <cstddef>
#include <span>

#include "iv/host/Frame.h"
#include "iv/host/FrameWriter.h"
#include "iv/ports/ByteLink.h"

namespace iv::host {

// A link whose messages go out as frames of one kind, so that what sends over
// a ByteLink need not know of frames.
class FrameLink final : public ports::ByteLink {
 public:
  // i_writer must outlive this object.
  FrameLink(FrameWriter& i_writer, FrameKind i_kind);

  // A message too large for a frame is dropped, as one is when the pipe is
  // broken.
  void send(std::span<const std::byte> i_message) override;

 private:
  FrameWriter& m_writer;
  FrameKind m_kind;
};

}  // namespace iv::host
