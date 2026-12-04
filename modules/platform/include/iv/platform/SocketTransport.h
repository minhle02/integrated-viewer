#pragma once

#include <cstdint>
#include <expected>
#include <memory>

#include "iv/adb/Stream.h"
#include "iv/adb/Transport.h"
#include "iv/base/Error.h"

namespace iv::platform {

// Streams over TCP to an adb server on this machine. Not for the web, and not
// yet for Windows.
class SocketTransport final : public adb::Transport {
 public:
  // The port the adb server listens on is 5037.
  explicit SocketTransport(const uint16_t i_port);

  std::expected<std::unique_ptr<adb::Stream>, base::Error> open() override;

 private:
  uint16_t m_port;
};

}  // namespace iv::platform
