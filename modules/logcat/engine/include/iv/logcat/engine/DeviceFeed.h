#pragma once

#include <memory>

#include "iv/logcat/engine/Looper.h"
#include "iv/ports/DeviceService.h"

namespace iv::logcat {

// Brings the devices to a session's looper.
class DeviceFeed final : public ports::DeviceListener {
 public:
  explicit DeviceFeed(std::shared_ptr<Looper> i_looper);

  void devicesChanged(const ports::DeviceSnapshot& i_snapshot) override;

 private:
  std::shared_ptr<Looper> m_looper;
};

}  // namespace iv::logcat
