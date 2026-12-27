#pragma once

#include "WindowPlugins.h"
#include "iv/mvu/Dispatch.h"
#include "iv/mvu/EffectRunner.h"
#include "iv/settingspage/app/SettingsPageCmd.h"
#include "iv/settingspage/app/SettingsPageMsg.h"

namespace iv::apps {

// Carries out the commands of the settings page on the catalog and the plugins
// of the window.
class SettingsPageEffects final
    : public mvu::EffectRunner<settingspage::SettingsPageCmd,
                               settingspage::SettingsPageMsg> {
 public:
  // The plugins must outlive this object.
  explicit SettingsPageEffects(WindowPlugins& o_plugins)
      : m_plugins(&o_plugins) {}

  void run(
      const settingspage::SettingsPageCmd& i_cmd,
      const mvu::Dispatch<settingspage::SettingsPageMsg>& i_dispatch) override;

 private:
  WindowPlugins* m_plugins;
};

}  // namespace iv::apps
