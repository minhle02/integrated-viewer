#pragma once

#include <functional>
#include <memory>

#include "iv/logcat/api/Engine.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/logcat/engine/Ports.h"

namespace iv::bridge {

// Gives the app an engine in the same process. It is the one place an app
// chooses where its engine runs.
class LocalBridge {
 public:
  // What i_ports refers to must outlive the engine, and the tasks it posts, so
  // destroy the engine before shutting the pool down. i_wake is called when
  // events are waiting. It must not throw.
  static std::unique_ptr<logcat::Engine> connect(
      const logcat::Ports i_ports, const logcat::EngineSettings& i_settings,
      std::function<void()> i_wake);
};

}  // namespace iv::bridge
