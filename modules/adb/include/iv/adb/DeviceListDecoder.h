#pragma once

#include <cstddef>
#include <expected>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "iv/base/Error.h"

namespace iv::adb {

// A device as the server lists it.
struct DeviceEntry {
  std::string serial;
  std::string state;  // such as "device", "offline" or "unauthorized"
};

// Reads the data of "host:track-devices": each time the devices change, the
// server sends the whole list again, after its length. It does no I/O.
class DeviceListDecoder {
 public:
  /**
   * @brief Takes what arrived from the server.
   *
   * @return The newest list that these bytes completed, or `std::nullopt` if
   *         they completed none. An error means the data is not understood, and
   *         nothing more should be fed.
   */
  std::expected<std::optional<std::vector<DeviceEntry>>, base::Error> feed(
      const std::span<const std::byte> i_bytes);

 private:
  std::string m_pending;  // not yet a whole list
};

}  // namespace iv::adb
