#include "Provider.h"

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <thread>
#include <utility>

#include "SettingsFolder.h"
#include "iv/bridge/LocalBridge.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/io/Router.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/platform/AdbLocator.h"
#include "iv/platform/DiskCacheStore.h"
#include "iv/platform/DiskKvBackend.h"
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

std::unique_ptr<platform::RoutedFileSystem>
Provider<platform::RoutedFileSystem>::create(
    ports::FileSystem& i_disk, ports::TempFileStore* const i_captures) {
  auto files = std::make_unique<platform::RoutedFileSystem>();
  files->route(ports::VOLUME_ID_FILES, i_disk);
  if (i_captures != nullptr) {
    files->route(ports::VOLUME_ID_CAPTURES, *i_captures);
  }
  return files;
}

std::unique_ptr<ports::CacheStore> Provider<ports::CacheStore>::create() {
  return std::make_unique<platform::DiskCacheStore>();
}

std::expected<std::unique_ptr<ports::KvBackend>, base::Error>
Provider<ports::KvBackend>::create(const std::string_view i_profile) {
  const auto folder = apps::SettingsFolder::of(i_profile);
  if (!folder) {
    return std::unexpected(folder.error());
  }
  return std::make_unique<platform::DiskKvBackend>(*folder);
}

std::unique_ptr<platform::ThreadPool> Provider<platform::ThreadPool>::create() {
  return std::make_unique<platform::ThreadPool>(workerCount());
}

std::expected<std::unique_ptr<ui::Window>, base::Error>
Provider<ui::Window>::create(const bool i_visible, const std::string& i_title) {
  ui::WindowSettings settings;
  settings.title = i_title;
  settings.width = 1440U;
  settings.height = 900U;
  settings.visible = i_visible;
  return ui::Window::create(settings);
}

std::unique_ptr<logcat::Engine> Provider<logcat::Engine>::create(
    const logcat::Ports i_ports, std::function<void()> i_wake) {
  logcat::EngineSettings settings;
  settings.bufferCount = workerCount() + 1U;
  return bridge::LocalBridge::connect(i_ports, settings, std::move(i_wake));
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
    io::Router& o_router, adb::Transport& i_transport,
    ports::ServerLauncher& i_launcher) {
  return std::make_unique<device::AdbDeviceService>(
      o_router, i_transport, i_launcher, device::AdbTimes{});
}

std::filesystem::path Provider<ports::TempFileStore>::folder() {
  // Should the system not say where the program is, the folder it was started
  // in is used.
  return platform::ExecutablePath::folder().value_or(".") / "temp-live-run";
}

std::unique_ptr<ports::TempFileStore> Provider<ports::TempFileStore>::create() {
  return std::make_unique<platform::DiskTempFileStore>(folder(), "logcat");
}

std::unique_ptr<logcat::CaptureService>
Provider<logcat::CaptureService>::create(io::Router& o_router,
                                         ports::DeviceService& i_devices,
                                         ports::TempFileStore& i_captures,
                                         std::function<void()> i_wake) {
  return std::make_unique<logcat::CaptureService>(
      o_router, i_devices, i_captures, std::move(i_wake));
}

}  // namespace iv::desktop
