#include "SettingsPageEffects.h"

#include <variant>

#include "iv/mvu/Overloaded.h"

namespace iv::apps {

void SettingsPageEffects::run(
    const settingspage::SettingsPageCmd& i_cmd,
    const mvu::Dispatch<settingspage::SettingsPageMsg>& i_dispatch) {
  std::visit(
      mvu::Overloaded{
          [&](const settingspage::WriteOption& i_write) {
            auto kept =
                m_plugins->catalog().write(i_write.option, i_write.value);
            if (!kept) {
              i_dispatch.send(settingspage::OptionRefused{
                  .option = i_write.option,
                  .refused = {.text = i_write.text,
                              .reason = std::move(kept.error())}});
            }
          },
          [&](const settingspage::ResetOption& i_reset) {
            m_plugins->catalog().reset(i_reset.option);
          },
          [&](const settingspage::SwitchPlugin& i_switch) {
            m_plugins->setOff(i_switch.name, i_switch.off);
          },
          [&](const settingspage::ReloadPlugins&) { m_plugins->reload(); },
      },
      i_cmd);
}

}  // namespace iv::apps
