#pragma once

#include <cstdint>
#include <string>

#include "iv/mvu/Dispatch.h"
#include "iv/plugin/core/PluginDevice.h"
#include "iv/scrcpy/app/MirrorMsg.h"

namespace iv::scrcpy {

// The device of the plugins, as messages of the mirror. What the mirror cannot
// take (no mirror runs) is dropped by the update, not here.
class MirrorPluginDevice final : public plugin::PluginDevice {
 public:
  // The dispatcher must not outlive what it sends to.
  explicit MirrorPluginDevice(mvu::Dispatch<MirrorMsg> i_dispatch);

  void key(plugin::KeyAction i_action, uint32_t i_code) override;
  void touch(plugin::TouchAction i_action, float i_x, float i_y,
             uint32_t i_finger) override;
  void text(std::string i_utf8) override;
  void shell(std::string i_command) override;

 private:
  mvu::Dispatch<MirrorMsg> m_dispatch;
};

}  // namespace iv::scrcpy
