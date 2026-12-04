#pragma once

#include <cstdint>
#include <expected>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "iv/base/Error.h"
#include "iv/ports/LiveSource.h"

namespace iv::ports {

// Whether a device can be used.
enum DeviceStatus : uint8_t {
  DEVICE_STATUS_READY = 0,
  DEVICE_STATUS_OFFLINE,
  DEVICE_STATUS_UNAUTHORIZED,  // the user has not allowed this computer
  DEVICE_STATUS_OTHER,
  DEVICE_STATUS_MAX,
};

struct Device {
  std::string serial;
  DeviceStatus status = DEVICE_STATUS_OTHER;
};

// The devices there are, or why that cannot be known.
struct DeviceSnapshot {
  std::vector<Device> devices;
  std::optional<base::Error> error;
};

// Is told of the devices.
class DeviceListener {
 public:
  virtual ~DeviceListener() = default;

  // Called on any thread. It must return soon, and not call the service.
  virtual void devicesChanged(const DeviceSnapshot& i_snapshot) = 0;
};

// The devices, and their logs. Any thread may call it.
class DeviceService {
 public:
  virtual ~DeviceService() = default;

  // i_listener is told of the devices once they are known, and after every
  // change, until unwatch.
  virtual void watch(DeviceListener& i_listener) = 0;

  // The listener is not called after this returns.
  virtual void unwatch(DeviceListener& i_listener) = 0;

  // Tries again to reach the devices, now and with everything that can be done
  // for it, such as starting a server.
  virtual void retry() = 0;

  // Starts the log of a device, from now on. It may take seconds, so it is not
  // for the UI thread.
  virtual std::expected<std::unique_ptr<LiveSource>, base::Error> openLogcat(
      const std::string& i_serial) = 0;
};

}  // namespace iv::ports
