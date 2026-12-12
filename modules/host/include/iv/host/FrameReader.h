#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <expected>
#include <optional>
#include <span>
#include <vector>

#include "iv/base/Error.h"
#include "iv/host/Frame.h"

namespace iv::host {

// Finds the frames in the bytes of a pipe, which come in any cut. Not for
// several threads.
class FrameReader {
 public:
  // A frame whose length is above i_maxPayload ends the stream.
  explicit FrameReader(uint32_t i_maxPayload = MAX_FRAME_BYTES);

  // Takes the next bytes. Once it has failed it fails again, with the same
  // error, and takes nothing.
  std::expected<void, base::Error> feed(std::span<const std::byte> i_bytes);

  // The oldest frame that is whole, or nothing.
  std::optional<Frame> next();

  // Some of a frame has come, and not all of it: if the pipe ends now, it
  // ended in the middle of one.
  bool midFrame() const;

 private:
  uint32_t m_maxPayload;
  std::array<std::byte, FRAME_HEADER_BYTES> m_header{};
  size_t m_headerHave = 0U;
  bool m_inPayload = false;  // the header is read, the payload is not whole
  uint8_t m_kind = 0U;
  uint32_t m_wanted = 0U;
  std::vector<std::byte> m_payload;
  std::deque<Frame> m_done;
  std::optional<base::Error> m_failed;
};

}  // namespace iv::host
