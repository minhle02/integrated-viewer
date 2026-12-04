#include "Provider.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <thread>
#include <utility>

#include "iv/device/AdbDeviceService.h"
#include "iv/logcat/engine/SessionSettings.h"
#include "iv/platform/AdbLocator.h"
#include "iv/platform/DiskTempFileStore.h"
#include "iv/platform/ExecutablePath.h"
#include "iv/platform/ProcessServerLauncher.h"
#include "iv/platform/SocketTransport.h"
#include "iv/platform/StdFileSystem.h"

namespace iv::desktop {
namespace {

// How long "adb start-server" may take.
constexpr std::chrono::seconds ADB_START_PATIENCE{15};

// One thread per core, but no more than 6: that keeps up with a disk of
// 1.4 GB/s, and leaves the other cores to the rest of the machine.
// hardware_concurrency() is 0 when the count is not known.
uint32_t workerCount() {
  return std::clamp(std::thread::hardware_concurrency(), 2U, 6U);
}

}  // namespace

std::unique_ptr<ports::FileSystem> Provider<ports::FileSystem>::create() {
  return std::make_unique<platform::StdFileSystem>();
}

std::unique_ptr<platform::ThreadPool> Provider<platform::ThreadPool>::create() {
  return std::make_unique<platform::ThreadPool>(workerCount());
}

std::expected<std::unique_ptr<ui::Window>, base::Error>
Provider<ui::Window>::create(const bool i_visible) {
  ui::WindowSettings settings;
  settings.title = "Integrated Viewer";
  settings.width = 1440U;
  settings.height = 900U;
  settings.visible = i_visible;
  return ui::Window::create(settings);
}

std::unique_ptr<logcat::InputManager> Provider<logcat::InputManager>::create(
    logcat::Looper& i_looper) {
  return std::make_unique<logcat::InputManager>(i_looper);
}

std::unique_ptr<logcat::Session> Provider<logcat::Session>::create(
    const logcat::Ports i_ports, std::shared_ptr<logcat::Looper> i_looper,
    std::function<void()> i_wake) {
  logcat::SessionSettings settings;
  settings.bufferCount = workerCount() + 1U;
  return std::make_unique<logcat::Session>(i_ports, std::move(i_looper),
                                           settings, std::move(i_wake));
}

std::unique_ptr<adb::Transport> Provider<adb::Transport>::create() {
  return std::make_unique<platform::SocketTransport>(
      platform::AdbLocator::serverPort());
}

std::unique_ptr<ports::ServerLauncher> Provider<ports::ServerLauncher>::create(
    const std::optional<std::filesystem::path>& i_adb) {
  return std::make_unique<platform::ProcessServerLauncher>(
      platform::AdbLocator::find(i_adb, platform::AdbLocator::environment()),
      ADB_START_PATIENCE);
}

std::unique_ptr<ports::DeviceService> Provider<ports::DeviceService>::create(
    adb::Transport& i_transport, ports::ServerLauncher& i_launcher) {
  return std::make_unique<device::AdbDeviceService>(i_transport, i_launcher,
                                                    device::AdbTimes{});
}

std::unique_ptr<ports::TempFileStore> Provider<ports::TempFileStore>::create() {
  // Should the system not say where the program is, the folder it was started
  // in is used.
  const std::filesystem::path beside =
      platform::ExecutablePath::folder().value_or(".");
  return std::make_unique<platform::DiskTempFileStore>(beside / "temp-live-run",
                                                       "logcat");
}

}  // namespace iv::desktop
