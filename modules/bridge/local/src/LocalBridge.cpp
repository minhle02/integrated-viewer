#include "iv/bridge/LocalBridge.h"

#include <utility>

#include "iv/logcat/engine/ThreadedEngine.h"

namespace iv::bridge {

std::unique_ptr<logcat::Engine> LocalBridge::connect(
    const logcat::Ports i_ports, const logcat::EngineSettings& i_settings,
    std::function<void()> i_wake) {
  return std::make_unique<logcat::ThreadedEngine>(i_ports, i_settings,
                                                  std::move(i_wake));
}

}  // namespace iv::bridge
