#pragma once

#include <functional>
#include <memory>
#include <optional>

#include "Wiring.h"
#include "iv/adb/Transport.h"
#include "iv/logcat/capture/CaptureService.h"
#include "iv/platform/BrowserDownload.h"
#include "iv/platform/BrowserFilePicker.h"
#include "iv/platform/OpfsCacheStore.h"
#include "iv/platform/PickedFiles.h"
#include "iv/platform/ProgramLoop.h"
#include "iv/platform/RoutedFileSystem.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/TempFileStore.h"
#include "iv/ui/Window.h"

namespace iv::web {

// A page with an engine of its own. It opens the files picked in the browser,
// and where the page offers devices, streams from them into captures.
class LocalWiring final : public Wiring {
 public:
  // Starts the engine's thread. i_window, i_pool and i_caches must outlive
  // this object.
  LocalWiring(ui::Window& i_window, platform::ThreadPool& i_pool,
              platform::OpfsCacheStore& i_caches);

  logcat::Engine& engine() override { return *m_engine; }
  void chooseFiles(logcat::Host::FilesDone i_done) override;
  void addVolumes(logcat::Volumes& o_volumes) override;
  logcat::Streamer* streamer() override {
    return m_devices ? m_devices->streamer.get() : nullptr;
  }
  ports::DeviceService* devices() override {
    return m_devices ? m_devices->service.get() : nullptr;
  }
  ports::TempFileStore* captures() override {
    return m_devices ? m_devices->captures.get() : nullptr;
  }

 private:
  // What streaming takes: a page has all of it or none.
  struct DeviceParts {
    std::unique_ptr<adb::Transport> transport;
    // The loop of the device features. It runs once they are made, and stops
    // before they end.
    std::unique_ptr<platform::ProgramLoop> loop;
    std::unique_ptr<ports::DeviceService> service;
    std::unique_ptr<ports::TempFileStore> captures;
    // Where the files to download are made.
    std::unique_ptr<ports::TempFileStore> saves;
    std::unique_ptr<logcat::CaptureService> streamer;
    // Last, after the last feature of the loop, so that the loop stops first.
    std::optional<platform::ProgramLoop::Running> running;
  };

  static std::optional<DeviceParts> makeDeviceParts(
      std::function<void()> i_wake);

  ui::Window& m_window;
  platform::ThreadPool& m_pool;
  std::unique_ptr<platform::PickedFiles> m_picked;
  std::unique_ptr<platform::BrowserFilePicker> m_picker;
  std::unique_ptr<ports::FileSystem> m_pickedFiles;
  std::optional<DeviceParts> m_devices;
  platform::BrowserDownload m_download;
  // What the engine opens: the picked files, and the captures.
  std::unique_ptr<platform::RoutedFileSystem> m_files;
  // Last, as it uses what is above.
  std::unique_ptr<logcat::Engine> m_engine;
};

}  // namespace iv::web
