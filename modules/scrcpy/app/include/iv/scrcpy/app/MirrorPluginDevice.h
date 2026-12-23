#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "iv/mvu/Dispatch.h"
#include "iv/plugin/core/PluginDevice.h"
#include "iv/scrcpy/app/ExecInbox.h"
#include "iv/scrcpy/app/MirrorMsg.h"

namespace iv::scrcpy {

// The device of the plugins, as messages of the mirror. What the mirror cannot
// take (no mirror runs) is dropped by the update, not here.
class MirrorPluginDevice final : public plugin::PluginDevice {
 public:
  // The dispatcher must not outlive what it sends to, and the inbox, where the
  // answers of commands come, must outlive this object.
  MirrorPluginDevice(mvu::Dispatch<MirrorMsg> i_dispatch, ExecInbox& o_inbox);

  void key(plugin::KeyAction i_action, uint32_t i_code) override;
  void touch(plugin::TouchAction i_action, float i_x, float i_y,
             uint64_t i_pointer) override;
  void text(std::string i_utf8) override;
  void shell(std::string i_command) override;
  uint64_t exec(std::string i_command,
                std::chrono::milliseconds i_time) override;
  std::vector<plugin::ExecDone> takeExecDone() override;

 private:
  mvu::Dispatch<MirrorMsg> m_dispatch;
  ExecInbox& m_inbox;
  uint64_t m_lastTicket = 0U;
};

}  // namespace iv::scrcpy
