#pragma once

#include <cstdint>
#include <functional>
#include <string>

#include "iv/mvu/Dispatch.h"
#include "iv/plugin/core/DeviceChannels.h"
#include "iv/scrcpy/app/MirrorMsg.h"
#include "iv/scrcpy/app/MirrorState.h"

namespace iv::scrcpy {

// The scrcpyChannel of one mirror, as the plugins see it: their input goes to
// the mirror's update as messages. On the UI thread.
class MirrorScrcpyChannel final : public plugin::ScrcpyChannel {
 public:
  // i_state gives the mirror's state now. Both must outlive this object.
  MirrorScrcpyChannel(mvu::Dispatch<MirrorMsg> i_dispatch,
                      std::function<const MirrorState&()> i_state);

  bool ready() const override;
  plugin::ScreenInfo display() const override;
  void key(plugin::KeyAction i_action, uint32_t i_code) override;
  void touch(plugin::TouchAction i_action, float i_x, float i_y,
             uint64_t i_pointer) override;
  void text(std::string i_utf8) override;

 private:
  mvu::Dispatch<MirrorMsg> m_dispatch;
  std::function<const MirrorState&()> m_state;
};

}  // namespace iv::scrcpy
