#pragma once

#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "iv/mvu/Dispatch.h"
#include "iv/plugin/core/PluginDevice.h"
#include "iv/scrcpy/api/MirrorStream.h"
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
  std::shared_ptr<plugin::DeviceStream> spawn(std::string i_command) override;
  std::shared_ptr<plugin::DeviceStream> connect(std::string i_address) override;
  std::shared_ptr<plugin::DeviceJob> push(
      std::shared_ptr<const base::ByteSource> i_data, std::string i_path,
      uint32_t i_mode) override;

 private:
  std::shared_ptr<plugin::DeviceStream> open(StreamTarget i_target);

  mvu::Dispatch<MirrorMsg> m_dispatch;
  ExecInbox& m_inbox;
  uint64_t m_lastTicket = 0U;
  // The streams that the plugins opened, to count those that are open.
  std::vector<std::weak_ptr<MirrorStream>> m_streams;
};

}  // namespace iv::scrcpy
