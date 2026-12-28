#pragma once

#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "iv/adbdevicejobs/AdbDeviceJobsClient.h"
#include "iv/adbdevicejobs/AdbDeviceJobsHub.h"
#include "iv/adbdevicejobs/JobStream.h"
#include "iv/base/ByteSource.h"
#include "iv/plugin/core/DeviceChannels.h"

namespace iv::apps {

// The adbDeviceChannel of a window: the device that the device bar chose, over
// the device jobs. When the device changes, or goes, the streams and the copies
// end as with no device. On the UI thread.
class WindowAdbDeviceChannel final : public plugin::AdbDeviceChannel {
 public:
  // i_serial gives the serial of the device that the device bar chose now;
  // none: no device. i_wake asks the window for a frame, on any thread. The hub
  // must outlive this object.
  WindowAdbDeviceChannel(adbdevicejobs::AdbDeviceJobsHub& o_hub,
                         std::function<std::optional<std::string>()> i_serial,
                         std::function<void()> i_wake);

  bool ready() const override;
  void shell(std::string i_command) override;
  uint64_t exec(std::string i_command,
                std::chrono::milliseconds i_time) override;
  std::vector<plugin::ExecDone> takeExecDone() override;
  std::shared_ptr<plugin::DeviceStream> spawn(std::string i_command) override;
  std::shared_ptr<plugin::DeviceStream> openTunnel(
      std::string i_address) override;
  std::shared_ptr<plugin::DeviceJob> push(
      std::shared_ptr<const base::ByteSource> i_data, std::string i_path,
      uint32_t i_mode) override;

 private:
  // The serial now. Ends the work of the device before, if it changed.
  std::optional<std::string> follow();
  std::shared_ptr<plugin::DeviceStream> open(
      const adbdevicejobs::StreamTarget& i_target);

  std::function<std::optional<std::string>()> m_serial;
  adbdevicejobs::AdbDeviceJobsClient m_client;
  // The device of the last call.
  std::optional<std::string> m_followed;
  // The answers of exec with no device, for the next takeExecDone.
  std::vector<plugin::ExecDone> m_refused;
  std::vector<std::weak_ptr<adbdevicejobs::JobStream>> m_streams;
  uint64_t m_lastTicket = 0U;
};

}  // namespace iv::apps
