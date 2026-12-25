#pragma once

#include "iv/io/Router.h"

namespace iv::io {

// The loop of the device features, with its looper, reactor and router: a
// thread of its own on desktop, the main thread on the web.
class DeviceLoop {
 public:
  DeviceLoop() = default;
  DeviceLoop(const DeviceLoop&) = delete;
  DeviceLoop& operator=(const DeviceLoop&) = delete;
  DeviceLoop(DeviceLoop&&) = delete;
  DeviceLoop& operator=(DeviceLoop&&) = delete;
  virtual ~DeviceLoop() = default;

  // Add the features before start.
  virtual Router& router() = 0;
  // Call once, after the features are added.
  virtual void start() = 0;
};

}  // namespace iv::io
