#pragma once

#include <functional>
#include <memory>
#include <optional>

#include "WebVolumes.h"
#include "iv/logcat/api/Engine.h"
#include "iv/logcat/api/Streamer.h"
#include "iv/logcat/app/Host.h"
#include "iv/logcat/app/volumes/Volumes.h"
#include "iv/logcat/capture/CaptureService.h"
#include "iv/platform/BrowserFilePicker.h"
#include "iv/platform/OpfsCacheStore.h"
#include "iv/platform/PickedFiles.h"
#include "iv/platform/RoutedFileSystem.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/TempFileStore.h"
#include "iv/ui/Window.h"

namespace iv::io {
class Router;
}  // namespace iv::io

namespace iv::web {

// The engine of the page and what it works on. It opens the files picked in the
// browser, and where the page offers devices, streams from them into captures.
class Wiring final {
 public:
  // Starts the engine's thread. i_temp gives the files of the plugins' helpers.
  // All but i_downloads must outlive this object, and so must what that refers
  // to. The loop of i_router starts after this object is made.
  Wiring(ui::Window& i_window, io::Router& o_router,
         platform::ThreadPool& i_pool, platform::OpfsCacheStore& i_caches,
         ports::FileSystem& i_temp, const WebVolumes::Downloads& i_downloads);

  logcat::Engine& engine() { return *m_engine; }
  // As Host::chooseFiles, but the caller wakes the window for the answer.
  void chooseFiles(logcat::Host::FilesDone i_done);
  // The files of the user that the engine opens.
  platform::PickedFiles& picked() { return *m_picked; }
  // Adds the volumes the explorer shows on this page. This object must outlive
  // them.
  void addVolumes(logcat::Volumes& o_volumes);
  // These three are null where the page has no devices: the streams of their
  // logs, the devices for the menu bar, and the captures, which a fork reads.
  logcat::Streamer* streamer() {
    return m_devices ? m_devices->streamer.get() : nullptr;
  }
  ports::DeviceService* devices() {
    return m_devices ? m_devices->service.get() : nullptr;
  }
  ports::TempFileStore* captures() const {
    return m_devices ? m_devices->captures.get() : nullptr;
  }

 private:
  // What streaming takes: a page has all of it or none.
  struct DeviceParts {
    std::unique_ptr<ports::DeviceService> service;
    std::unique_ptr<ports::TempFileStore> captures;
    std::unique_ptr<logcat::CaptureService> streamer;
  };

  static std::optional<DeviceParts> makeDeviceParts(
      io::Router& o_router, std::function<void()> i_wake);

  ui::Window& m_window;
  platform::ThreadPool& m_pool;
  std::unique_ptr<platform::PickedFiles> m_picked;
  std::unique_ptr<platform::BrowserFilePicker> m_picker;
  std::unique_ptr<ports::FileSystem> m_pickedFiles;
  std::optional<DeviceParts> m_devices;
  WebVolumes::Downloads m_downloads;
  // What the engine opens: the picked files, and the captures.
  std::unique_ptr<platform::RoutedFileSystem> m_files;
  // Last, as it uses what is above.
  std::unique_ptr<logcat::Engine> m_engine;
};

}  // namespace iv::web
