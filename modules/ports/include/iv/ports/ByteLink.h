#pragma once

#include <cstddef>
#include <span>

namespace iv::ports {

// What carries messages to the other end of a connection, one whole message
// per call. What comes back is handed to the link's owner by whatever receives
// it: the link only sends.
class ByteLink {
 public:
  virtual ~ByteLink() = default;

  // Sends a message. Does not wait for it to arrive. A link that is closed
  // drops it: its owner is told it closed.
  virtual void send(std::span<const std::byte> i_message) = 0;
};

}  // namespace iv::ports
