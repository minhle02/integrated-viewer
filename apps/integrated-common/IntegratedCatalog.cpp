#include "IntegratedCatalog.h"

#include <utility>

#include "ConfigSettingsParts.h"
#include "FilterSetsPart.h"
#include "LayoutSettings.h"
#include "QuickGroupsPart.h"

namespace iv::apps {

config::ConfigCatalog IntegratedCatalog::make(
    const WindowPlugins& i_plugins, mvu::Runtime<logcat::AppUpdate>& o_logcat,
    mvu::Runtime<terminal::TerminalUpdate>& o_terminal) {
  config::ConfigCatalog catalog{
      .lists = {FilterSetsPart::make(
                    [logcat = &o_logcat]() -> const logcat::AppState& {
                      return logcat->state();
                    },
                    [logcat = &o_logcat](logcat::AppMsg i_msg) {
                      logcat->dispatch(std::move(i_msg));
                    }),
                QuickGroupsPart::make(
                    [terminal =
                         &o_terminal]() -> const terminal::TerminalState& {
                      return terminal->state();
                    },
                    [terminal = &o_terminal](terminal::TerminalMsg i_msg) {
                      terminal->dispatch(std::move(i_msg));
                    })},
      .settings = ConfigSettingsParts::all(&i_plugins)};
  // Before the plugins, as the export window lists them.
  catalog.settings.insert(catalog.settings.end() - 1, LayoutSettings::part());
  return catalog;
}

void IntegratedCatalog::asked(ConfigWindow& o_config,
                              const terminal::QuickTransfer i_transfer) {
  if (i_transfer == terminal::QUICK_TRANSFER_IMPORT) {
    o_config.importPressed();
    return;
  }
  o_config.exportList(QuickGroupsPart::ID);
}

}  // namespace iv::apps
