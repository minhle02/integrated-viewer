#include "Provider.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <format>
#include <span>
#include <string>
#include <thread>
#include <utility>

#include "iv/bridge/LocalBridge.h"
#include "iv/bridge/RpcBridge.h"
#include "iv/device/AdbDeviceService.h"
#include "iv/io/Router.h"
#include "iv/logcat/engine/EngineSettings.h"
#include "iv/platform/BrowserFileSystem.h"
#include "iv/platform/BrowserKvBackend.h"
#include "iv/platform/BrowserTransport.h"
#include "iv/platform/OpfsCacheStore.h"
#include "iv/platform/OpfsTempFileStore.h"

namespace iv::web {
namespace {

// As on desktop. These and the session's thread are started before main(), so
// the count of those in CMakeLists.txt follows this.
uint32_t workerCount() {
  return std::clamp(std::thread::hardware_concurrency(), 2U, 6U);
}

}  // namespace

std::unique_ptr<platform::PickedFiles>
Provider<platform::PickedFiles>::create() {
  return std::make_unique<platform::PickedFiles>();
}

std::unique_ptr<platform::BrowserFilePicker>
Provider<platform::BrowserFilePicker>::create(platform::PickedFiles& o_files) {
  return std::make_unique<platform::BrowserFilePicker>(o_files);
}

std::unique_ptr<platform::RoutedFileSystem>
Provider<platform::RoutedFileSystem>::create(ports::FileSystem& i_picked,
                                             ports::TempFileStore* i_captures) {
  auto files = std::make_unique<platform::RoutedFileSystem>();
  files->route(ports::VOLUME_ID_FILES, i_picked);
  if (i_captures != nullptr) {
    files->route(ports::VOLUME_ID_CAPTURES, *i_captures);
  }
  return files;
}

std::unique_ptr<ports::FileSystem> Provider<ports::FileSystem>::create(
    const platform::PickedFiles& i_files) {
  return std::make_unique<platform::BrowserFileSystem>(i_files);
}

std::unique_ptr<platform::OpfsCacheStore>
Provider<platform::OpfsCacheStore>::create() {
  return std::make_unique<platform::OpfsCacheStore>("iv_cache");
}

std::unique_ptr<ports::KvBackend> Provider<ports::KvBackend>::create(
    const std::string_view i_profile) {
  return std::make_unique<platform::BrowserKvBackend>(
      std::format("iv:{}:", i_profile));
}

std::unique_ptr<platform::ThreadPool> Provider<platform::ThreadPool>::create() {
  return std::make_unique<platform::ThreadPool>(workerCount());
}

std::expected<std::unique_ptr<ui::Window>, base::Error>
Provider<ui::Window>::create(const std::string& i_title) {
  ui::WindowSettings settings;
  settings.title = i_title;
  settings.fillPage = true;
  return ui::Window::create(settings);
}

std::unique_ptr<logcat::Engine> Provider<logcat::Engine>::create(
    const logcat::Ports i_ports, std::function<void()> i_wake) {
  logcat::EngineSettings settings;
  settings.bufferCount = workerCount() + 1U;
  return bridge::LocalBridge::connect(i_ports, settings, std::move(i_wake));
}

std::unique_ptr<logcat::Engine> Provider<logcat::Engine>::create(
    platform::BrowserRemote& i_remote, std::function<void()> i_wake) {
  auto engine =
      std::make_unique<bridge::RpcBridge>(i_remote, std::move(i_wake));
  bridge::RpcBridge& bridge = *engine;
  i_remote.listen(
      [&bridge](const std::span<const std::byte> i_message) {
        bridge.received(i_message);
      },
      [&bridge](const std::string& i_why) { bridge.closed(i_why); });
  return engine;
}

std::unique_ptr<platform::BrowserRemote>
Provider<platform::BrowserRemote>::create() {
  return std::make_unique<platform::BrowserRemote>();
}

std::unique_ptr<platform::RemoteFilePicker>
Provider<platform::RemoteFilePicker>::create() {
  return std::make_unique<platform::RemoteFilePicker>();
}

std::unique_ptr<platform::RemoteHostFiles>
Provider<platform::RemoteHostFiles>::create() {
  return std::make_unique<platform::RemoteHostFiles>();
}

std::unique_ptr<adb::Transport> Provider<adb::Transport>::create() {
  return std::make_unique<platform::BrowserTransport>(platform::BrowserTimes{});
}

std::unique_ptr<ports::DeviceService> Provider<ports::DeviceService>::create(
    io::Router& o_router, adb::Transport& i_transport) {
  return std::make_unique<device::AdbDeviceService>(o_router, i_transport,
                                                    device::AdbTimes{});
}

std::filesystem::path Provider<ports::TempFileStore>::folder() {
  return "temp-live-run";
}

std::unique_ptr<ports::TempFileStore> Provider<ports::TempFileStore>::create() {
  return std::make_unique<platform::OpfsTempFileStore>(folder().string(),
                                                       "logcat");
}

std::filesystem::path Provider<ports::TempFileStore>::savesFolder() {
  return "temp-save";
}

std::unique_ptr<ports::TempFileStore>
Provider<ports::TempFileStore>::createSaves() {
  return std::make_unique<platform::OpfsTempFileStore>(savesFolder().string(),
                                                       "save");
}

std::unique_ptr<logcat::CaptureService>
Provider<logcat::CaptureService>::create(io::Router& o_router,
                                         ports::DeviceService& i_devices,
                                         ports::TempFileStore& i_captures,
                                         std::function<void()> i_wake) {
  return std::make_unique<logcat::CaptureService>(
      o_router, i_devices, i_captures, std::move(i_wake));
}

}  // namespace iv::web
