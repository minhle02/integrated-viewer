#pragma once

#include <cstdint>
#include <expected>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "HelperEngine.h"
#include "PluginTempFiles.h"
#include "iv/bridge/EngineSwitch.h"
#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/AppState.h"
#include "iv/plugin/core/LogSources.h"
#include "iv/plugin/host/PluginHost.h"
#include "iv/ports/FileRef.h"

namespace iv::apps {

// The sources of logs that the plugins of a window add. To open one gives its
// engine to the switch, and its files to the logcat app. It gives itself to the
// host, and takes itself away when it ends. On the UI thread.
class WindowLogSources final : public plugin::LogSources {
 public:
  // The window that the sources are of. All but the functions must outlive this
  // object.
  struct Window {
    bridge::EngineSwitch& engines;
    plugin::PluginHost& host;
    const PluginTempFiles& tempFiles;
    // A source can have any full path, not only temporary files: true where the
    // engine of the app reads the disk.
    bool opensPaths = false;
    // The state of the logcat app now.
    std::function<const logcat::AppState&()> read{};
    // Sends a message to the logcat app.
    std::function<void(logcat::AppMsg)> send{};
    // Shows a page that has the log, if the page shown has not.
    std::function<void()> showLog{};
    // Asks for a frame.
    std::function<void()> wake{};
  };

  explicit WindowLogSources(Window i_window);
  WindowLogSources(const WindowLogSources&) = delete;
  WindowLogSources& operator=(const WindowLogSources&) = delete;
  ~WindowLogSources() override;

  std::expected<uint64_t, std::string> add(
      plugin::LogSourceSpec i_spec) override;
  std::expected<void, std::string> open(uint64_t i_source) override;
  void remove(uint64_t i_source) override;

  // Once in each frame, after the step of the logcat app: hands over what the
  // helpers gave, and tells the plugins of the logs that no longer show.
  void poll();

 private:
  struct Source {
    std::string title;
    std::vector<ports::FileRef> files;
    std::unique_ptr<HelperEngine> engine;  // null: the local one reads them
  };
  // The newest open, until another log shows.
  struct Shown {
    uint64_t source = 0U;
    uint64_t number = 0U;  // as SourceOpened has it
  };

  // The files for the engine of the app, or the reason.
  std::expected<std::vector<ports::FileRef>, std::string> localFiles(
      const plugin::LogSourceSpec& i_spec) const;
  // Ends the sources whose engine is lost.
  void dropLost();
  // Sees whether the app shows another log now.
  void checkShown();

  Window m_window;
  std::map<uint64_t, Source> m_sources;
  uint64_t m_lastSource = 0U;
  uint64_t m_lastOpen = 0U;
  std::optional<Shown> m_shown;
  // What the plugins are told at the next poll: never within a call of one.
  std::vector<plugin::LogSourceClosed> m_closed;
};

}  // namespace iv::apps
