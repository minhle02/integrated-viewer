#pragma once

#include <chrono>
#include <cstddef>
#include <expected>
#include <memory>
#include <span>
#include <vector>

#include "iv/adb/Stream.h"
#include "iv/base/Error.h"
#include "iv/ports/DeviceChannel.h"

namespace iv::device {

// A stream of the adb server after its handshake: what came with the reply, and
// then the stream itself.
class StreamChannel final : public ports::DeviceChannel {
 public:
  StreamChannel(std::unique_ptr<adb::Stream> i_stream,
                std::vector<std::byte> i_first);

  std::expected<base::ReadResult, base::Error> read(
      const std::span<std::byte> o_buffer,
      const std::chrono::milliseconds i_timeout) override;

  // The stream has no timeout of its own for a write: cancel ends a write that
  // waits.
  std::expected<void, base::Error> write(
      const std::span<const std::byte> i_bytes,
      const std::chrono::milliseconds i_timeout) override;

  void cancel() override;

 private:
  std::unique_ptr<adb::Stream> m_stream;
  std::vector<std::byte> m_first;
  size_t m_taken = 0U;  // of m_first
};

}  // namespace iv::device
