#include "Provider.h"

#include <algorithm>
#include <cstdint>
#include <thread>
#include <utility>

#include "iv/device/AdbDeviceService.h"
#include "iv/logcat/engine/SessionSettings.h"
#include "iv/platform/BrowserFileSystem.h"
#include "iv/platform/BrowserTransport.h"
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

std::unique_ptr<ports::FileSystem> Provider<ports::FileSystem>::create(
    const platform::PickedFiles& i_files) {
  return std::make_unique<platform::BrowserFileSystem>(i_files);
}

std::unique_ptr<platform::ThreadPool> Provider<platform::ThreadPool>::create() {
  return std::make_unique<platform::ThreadPool>(workerCount());
}

std::expected<std::unique_ptr<ui::Window>, base::Error>
Provider<ui::Window>::create() {
  ui::WindowSettings settings;
  settings.title = "Integrated Viewer";
  settings.fillPage = true;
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
  return std::make_unique<platform::BrowserTransport>(platform::BrowserTimes{});
}

std::unique_ptr<ports::DeviceService> Provider<ports::DeviceService>::create(
    adb::Transport& i_transport) {
  return std::make_unique<device::AdbDeviceService>(i_transport,
                                                    device::AdbTimes{});
}

std::unique_ptr<ports::TempFileStore> Provider<ports::TempFileStore>::create() {
  return std::make_unique<platform::OpfsTempFileStore>("temp-live-run",
                                                       "logcat");
}

}  // namespace iv::web
