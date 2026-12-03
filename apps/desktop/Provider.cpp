#include "Provider.h"

#include <algorithm>
#include <cstdint>
#include <thread>
#include <utility>

#include "iv/logcat/engine/SessionSettings.h"
#include "iv/platform/StdFileSystem.h"

namespace iv::desktop {
namespace {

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

}  // namespace iv::desktop
