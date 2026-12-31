#pragma once

#include <vector>

#include "WindowPlugins.h"
#include "iv/config/app/ConfigCatalog.h"
#include "iv/kvstorage/Store.h"

namespace iv::apps {

// The parts of the configuration that are keys of the store, and that each app
// with a logcat view has.
class ConfigSettingsParts {
 public:
  static config::SettingsPart logView();
  static config::SettingsPart appearance();
  // The options of the plugins that are on, which plugins are off, and how
  // their panels show. The plugins must outlive the part. With none, the part
  // gives an export nothing.
  static config::SettingsPart plugins(const WindowPlugins* i_plugins);

  // The settings parts of every app with a logcat view.
  static std::vector<config::SettingsPart> all(const WindowPlugins* i_plugins);

  // Writes the settings of an import that wait, before the app reads any.
  // i_more are the parts that only this app has. With a null store, nothing.
  static void applyPending(kvstorage::Store* o_store,
                           std::vector<config::SettingsPart> i_more = {});
};

}  // namespace iv::apps
