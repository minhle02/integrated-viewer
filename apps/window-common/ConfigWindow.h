#pragma once

#include <cstddef>
#include <functional>
#include <optional>
#include <string_view>

#include "iv/config/app/ConfigCatalog.h"
#include "iv/config/app/ConfigEffects.h"
#include "iv/config/app/ConfigHost.h"
#include "iv/config/app/ConfigUpdate.h"
#include "iv/kvstorage/Store.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/ui/FilterPanel.h"
#include "iv/mvu/Runtime.h"
#include "iv/settingspage/ui/SettingsPageView.h"
#include "iv/ui/Look.h"

namespace iv::apps {

// The export and import windows of a window of the app, with the parts that
// its app has, and the banner for a restart. On the UI thread.
class ConfigWindow {
 public:
  // The host and the store must outlive this object, and so must what the
  // parts of the catalog read and change. With a null store, no settings are
  // exported or kept. i_wake asks for a frame.
  ConfigWindow(config::ConfigCatalog i_catalog, config::ConfigHost& o_host,
               kvstorage::Store* o_store, std::function<void()> i_wake);
  ConfigWindow(const ConfigWindow&) = delete;
  ConfigWindow& operator=(const ConfigWindow&) = delete;

  const config::ConfigCatalog& catalog() const { return m_catalog; }

  // Applies what the windows sent. Called once in each frame.
  void step() { m_runtime.step(); }
  // The window that is open, if one is, after the rest of the frame.
  void draw(const ui::Look& i_look);
  // The strip for a restart, in the current Dear ImGui window.
  void banner(const ui::Look& i_look);

  void importPressed();
  // The export of all parts.
  void exportAll();
  // The export of the items of one list, with all of them picked, or the one.
  void exportList(std::string_view i_list, std::optional<size_t> i_item = {});
  // What the Filters tab asked for.
  void asked(const logcat::FilterTransfer& i_transfer,
             const logcat::FiltersState& i_filters);
  // What the Settings page asked for.
  void asked(settingspage::ConfigurationRequest i_request);
  // Settings wait for the next start.
  void settingsKept();

 private:
  config::ConfigCatalog m_catalog;
  config::ConfigHost* m_host;
  kvstorage::Store* m_store;
  config::ConfigEffects m_effects;
  mvu::Runtime<config::ConfigUpdate> m_runtime;
};

}  // namespace iv::apps
