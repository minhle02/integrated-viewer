#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "WindowAdbDeviceChannel.h"
#include "iv/adbdevicejobs/AdbDeviceJobsHub.h"
#include "iv/plugin/host/PluginHost.h"

namespace iv::apps {

// The plugins of a window: the host, and the adbDeviceChannel that it gives
// them. Each mirror sets its scrcpyChannel on the host. The window ticks this
// object once in each frame, before it draws. On the UI thread.
class WindowPlugins {
 public:
  // What the window gives to its plugins.
  struct Window {
    // The serial of the device that the device bar chose now. None: no device.
    std::function<std::optional<std::string>()> serial;
    // Asks for a frame, on any thread.
    std::function<void()> wake;
    // Asks for a frame within so many milliseconds.
    std::function<void(uint32_t)> redrawWithin;
  };

  // The folders are in the order of PluginHost. i_assets gives the declared
  // files of the plugins; none: their folders. The hub must outlive this
  // object.
  WindowPlugins(std::vector<std::filesystem::path> i_folders,
                adbdevicejobs::AdbDeviceJobsHub& o_jobs, Window i_window,
                std::unique_ptr<plugin::AssetSource> i_assets = nullptr);
  WindowPlugins(const WindowPlugins&) = delete;
  WindowPlugins& operator=(const WindowPlugins&) = delete;

  plugin::PluginHost& host() { return m_host; }

  // Runs the plugins for this frame, and asks for the next frame that a task
  // needs.
  void tick();

 private:
  std::function<void(uint32_t)> m_redrawWithin;
  // Before the host: a plugin may call it while it ends.
  WindowAdbDeviceChannel m_adb;
  plugin::PluginHost m_host;
};

}  // namespace iv::apps
