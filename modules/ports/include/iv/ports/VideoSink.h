#pragma once

#include <expected>

#include "iv/base/Error.h"
#include "iv/ports/VideoPacket.h"

namespace iv::ports {

// Takes the packets of one video, in order, on one thread.
class VideoSink {
 public:
  virtual ~VideoSink() = default;

  // Must return soon. It may decode, but it must not wait for the UI. It fails
  // if the video cannot be read, and then the mirror ends.
  virtual std::expected<void, base::Error> push(VideoPacket i_packet) = 0;

  // The video ended. The next packet starts a new video, with a config packet.
  virtual void reset() = 0;
};

}  // namespace iv::ports
