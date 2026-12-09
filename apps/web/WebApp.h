#pragma once

#include <expected>
#include <functional>
#include <memory>

#include "BundledFonts.h"
#include "WebHost.h"
#include "iv/adb/Transport.h"
#include "iv/base/Error.h"
#include "iv/logcat/api/Engine.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/EngineSource.h"
#include "iv/logcat/app/LogcatEffects.h"
#include "iv/logcat/ui/AppView.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/BrowserDownload.h"
#include "iv/platform/BrowserFilePicker.h"
#include "iv/platform/BrowserRemote.h"
#include "iv/platform/OpfsCacheStore.h"
#include "iv/platform/PickedFiles.h"
#include "iv/platform/RemoteFilePicker.h"
#include "iv/platform/RoutedFileSystem.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/DeviceService.h"
#include "iv/ports/FileSystem.h"
#include "iv/ports/TempFileStore.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Window.h"

namespace iv::web {

// The whole web app. main() returns while the page lives on, so it is kept on
// the heap and never destroyed: closing the page ends everything.
class WebApp {
 public:
  // Starts the engine's thread.
  static std::expected<std::unique_ptr<WebApp>, base::Error> create();

  WebApp(const WebApp&) = delete;
  WebApp& operator=(const WebApp&) = delete;

  // What happens at each animation frame of the browser.
  void tick();

 private:
  using Runtime = mvu::Runtime<logcat::AppUpdate>;

  WebApp(apps::FontFiles i_fontFiles, std::unique_ptr<ui::Window> i_window,
         const ui::FontSet i_fonts);

  // In the order they depend on each other.
  apps::FontFiles m_fontFiles;  // the window reads from them
  std::unique_ptr<ui::Window> m_window;
  ui::FontSet m_fonts;
  // With a page that offers a remote engine, its connection and its files.
  // Then the engine is that one, and there are no devices.
  std::unique_ptr<platform::BrowserRemote> m_remote;
  std::unique_ptr<platform::RemoteFilePicker> m_remotePicker;
  // What the host of a remote engine lets the page do with its files, if it
  // offers a listing or saving.
  std::unique_ptr<platform::RemoteHostFiles> m_hostFiles;
  std::unique_ptr<platform::PickedFiles> m_picked;
  std::unique_ptr<platform::BrowserFilePicker> m_picker;
  std::unique_ptr<ports::FileSystem> m_pickedFiles;
  // For streams. All three are null on a page that offers no devices.
  std::unique_ptr<adb::Transport> m_transport;
  std::unique_ptr<ports::DeviceService> m_devices;
  std::unique_ptr<ports::TempFileStore> m_captures;
  // Where the files to download are made, with the captures: null without them.
  std::unique_ptr<ports::TempFileStore> m_saves;
  platform::BrowserDownload m_download;
  // What the engine opens: the picked files, and the captures of earlier
  // streams by their paths under the capture folder.
  std::unique_ptr<platform::RoutedFileSystem> m_files;
  std::unique_ptr<platform::OpfsCacheStore> m_caches;
  std::unique_ptr<platform::ThreadPool> m_pool;
  // After the pool, which it uses, and before what holds a reference to it.
  std::unique_ptr<logcat::Engine> m_engine;
  WebHost m_host;
  logcat::LogcatEffects m_effects;
  logcat::EngineSource m_source;
  Runtime m_runtime;
  std::function<void()> m_wake;
  logcat::AppViewMemory m_memory;
  logcat::AppViewResult m_after;  // of the last frame drawn
};

}  // namespace iv::web
