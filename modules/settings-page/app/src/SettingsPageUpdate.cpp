#include "iv/settingspage/app/SettingsPageUpdate.h"

#include <utility>
#include <variant>
#include <vector>

#include "iv/mvu/Overloaded.h"
#include "iv/options/OptionRules.h"

namespace iv::settingspage {

mvu::Step<SettingsPageUpdate::State, SettingsPageUpdate::Out>
SettingsPageUpdate::apply(State i_state, const Msg& i_msg) {
  State state = std::move(i_state);
  std::vector<Out> out;
  std::visit(
      mvu::Overloaded{
          [&](const SearchEdited& i_edited) { state.search = i_edited.text; },
          [&](const OptionEdited& i_edited) {
            auto value =
                options::OptionRules::parse(i_edited.spec, i_edited.text);
            if (!value) {
              state.refused.insert_or_assign(
                  i_edited.option,
                  RefusedText{.text = i_edited.text,
                              .reason = std::move(value.error())});
              return;
            }
            state.refused.erase(i_edited.option);
            out.emplace_back(WriteOption{.option = i_edited.option,
                                         .value = std::move(*value),
                                         .text = i_edited.text});
          },
          [&](const OptionReset& i_reset) {
            state.refused.erase(i_reset.option);
            out.emplace_back(ResetOption{i_reset.option});
          },
          [&](const OptionRefused& i_refused) {
            state.refused.insert_or_assign(i_refused.option, i_refused.refused);
          },
          [&](const PluginSwitched& i_switched) {
            out.emplace_back(
                SwitchPlugin{.name = i_switched.name, .off = i_switched.off});
          },
          [&](const PluginsReloaded&) {
            // The options of the plugins may be others now.
            state.refused.clear();
            out.emplace_back(ReloadPlugins{});
          },
          [&](const LogToggled& i_toggled) {
            if (state.logOpen == i_toggled.name) {
              state.logOpen.reset();
            } else {
              state.logOpen = i_toggled.name;
            }
          },
      },
      i_msg);
  return {std::move(state), std::move(out)};
}

}  // namespace iv::settingspage
