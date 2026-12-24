#pragma once

#include <expected>
#include <functional>
#include <memory>
#include <optional>
#include <vector>

#include "BundledFonts.h"
#include "WebHost.h"
#include "Wiring.h"
#include "iv/base/Error.h"
#include "iv/kvstorage/Store.h"
#include "iv/logcat/app/AppUpdate.h"
#include "iv/logcat/app/EngineSource.h"
#include "iv/logcat/app/LogcatEffects.h"
#include "iv/logcat/app/StreamSource.h"
#include "iv/logcat/app/volumes/Volumes.h"
#include "iv/logcat/ui/AppView.h"
#include "iv/mvu/Runtime.h"
#include "iv/platform/OpfsCacheStore.h"
#include "iv/platform/ThreadPool.h"
#include "iv/ports/KvBackend.h"
#include "iv/ui/Fonts.h"
#include "iv/ui/Tokens.h"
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

  // Writes the settings that wait. The page calls it when it is hidden or
  // closed, as it cannot be sure of another frame.
  void flushSettings();

 private:
  using Runtime = mvu::Runtime<logcat::AppUpdate>;

  WebApp(apps::FontFiles i_fontFiles, std::unique_ptr<ui::Window> i_window,
         const ui::FontSet i_fonts);

  // Where the app's messages come from: the engine, and the streamer if the
  // page has one.
  std::vector<std::reference_wrapper<mvu::Source<logcat::AppMsg>>> sources();

  // In the order they depend on each other.
  apps::FontFiles m_fontFiles;  // the window reads from them
  std::unique_ptr<ui::Window> m_window;
  ui::FontSet m_fonts;
  // What the engine uses, if it is the page's own. The caches are cleared at
  // the start on every page, as an earlier visit may have left some.
  std::unique_ptr<platform::OpfsCacheStore> m_caches;
  std::unique_ptr<platform::ThreadPool> m_pool;
  // After what it uses, and before what holds a reference to it.
  std::unique_ptr<Wiring> m_wiring;
  WebHost m_host;
  // The settings of the user, read before the first frame.
  std::unique_ptr<ports::KvBackend> m_settingsBackend;
  kvstorage::Store m_settings;
  logcat::Volumes m_volumes;  // filled before anything is asked of them
  logcat::LogcatEffects m_effects;
  logcat::EngineSource m_source;
  std::optional<logcat::StreamSource> m_streamSource;
  Runtime m_runtime;
  std::function<void()> m_wake;
  logcat::AppViewMemory m_memory;
  logcat::AppViewResult m_after;  // of the last frame drawn
  // The theme as the settings have it, to see when the user picks another.
  std::optional<ui::ThemeId> m_keptTheme;
};

}  // namespace iv::web
