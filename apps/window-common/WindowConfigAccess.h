#pragma once

#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <optional>
#include <string>

#include "iv/config/app/ConfigCatalog.h"
#include "iv/config/app/ConfigHost.h"
#include "iv/kvstorage/Store.h"
#include "iv/plugin/core/ConfigAccess.h"
#include "iv/plugin/host/PluginHost.h"

namespace iv::apps {

// The configuration of a window for its plugins, and the file chooser. It
// writes a change into the owners of the parts, and tells the plugins that
// listen when the configuration changes. It gives itself to the host, and takes
// itself away when it ends. On the UI thread.
class WindowConfigAccess final : public plugin::ConfigAccess,
                                 public plugin::FilePicker {
 public:
  // What the window does for it.
  struct Calls {
    // Settings wait for the next start.
    std::function<void()> settingsKept;
    // Asks for a frame within so many milliseconds.
    std::function<void(uint32_t)> redrawWithin;
  };
  // How long the settings must be still before the plugins hear of a change.
  static constexpr std::chrono::milliseconds QUIET{1000};

  // The catalog, the hosts and the store must outlive this object. With a null
  // store, no settings are read or kept, and no change is noticed.
  WindowConfigAccess(const config::ConfigCatalog& i_catalog,
                     config::ConfigHost& o_host, kvstorage::Store* o_store,
                     plugin::PluginHost& o_plugins, Calls i_calls);
  WindowConfigAccess(const WindowConfigAccess&) = delete;
  WindowConfigAccess& operator=(const WindowConfigAccess&) = delete;
  ~WindowConfigAccess() override;

  // Once each frame, after the plugins ran. The owners of the parts must have
  // taken the messages of the frame before.
  void tick(std::chrono::steady_clock::time_point i_now);

  std::string text() override;
  uint64_t apply(plugin::ApplyRequest i_request) override;
  std::shared_ptr<plugin::PickJob> pick() override;

 private:
  struct Queued {
    uint64_t ticket = 0U;
    plugin::ApplyRequest request;
  };

  // Writes one change. One that goes to an owner is finished at the next tick.
  void run(const Queued& i_queued);
  void finish(plugin::ApplyDone i_done);
  void notify(std::chrono::steady_clock::time_point i_now);
  void redraw(std::chrono::milliseconds i_within) const;
  uint64_t revision() const;

  const config::ConfigCatalog& m_catalog;
  config::ConfigHost& m_host;
  kvstorage::Store* m_store;
  plugin::PluginHost& m_plugins;
  Calls m_calls;
  std::deque<Queued> m_queue;
  // The change whose messages the owners have not taken yet.
  std::optional<plugin::ApplyDone> m_sent;
  uint64_t m_lastTicket = 0U;
  // The revision of the store that was seen last, and when it changed. None:
  // the plugins heard of it.
  uint64_t m_revision = 0U;
  std::optional<std::chrono::steady_clock::time_point> m_changedAt;
  // A file chooser is open. The chooser may answer after this object ended.
  std::shared_ptr<bool> m_picking = std::make_shared<bool>(false);
};

}  // namespace iv::apps
