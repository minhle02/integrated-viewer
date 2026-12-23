#include "iv/plugin/host/PanelSettings.h"

#include <string>

#include "iv/base/Log.h"
#include "iv/kvstorage/SettingKey.h"
#include "iv/kvstorage/Value.h"

namespace iv::plugin {
namespace {

constexpr std::string_view MODE_KEY = "mode";
constexpr std::string_view CHOSEN_KEY = "chosen";
constexpr std::string_view GRID_TEXT = "grid";
constexpr std::string_view SINGLE_TEXT = "single";

kvstorage::SettingKey keyOf(const std::string_view i_key) {
  return {std::string(PanelSettings::SECTION), std::string(i_key)};
}

}  // namespace

PanelChoice PanelSettings::read(const kvstorage::Store* const i_store) {
  PanelChoice choice;
  if (i_store == nullptr) {
    return choice;
  }
  if (i_store->getOr(keyOf(MODE_KEY), std::string(GRID_TEXT)) == SINGLE_TEXT) {
    choice.mode = PANEL_MODE_SINGLE;
  }
  choice.chosen = i_store->getOr(keyOf(CHOSEN_KEY), std::string());
  return choice;
}

void PanelSettings::write(kvstorage::Store& o_store,
                          const PanelChoice& i_choice) {
  o_store.setVersion(SECTION, VERSION);
  const std::string_view mode =
      i_choice.mode == PANEL_MODE_SINGLE ? SINGLE_TEXT : GRID_TEXT;
  auto stored = o_store.set(keyOf(MODE_KEY), std::string(mode));
  if (stored && i_choice.chosen.empty()) {
    o_store.remove(keyOf(CHOSEN_KEY));
  } else if (stored) {
    stored = o_store.set(keyOf(CHOSEN_KEY), i_choice.chosen);
  }
  if (!stored) {
    IV_LOG_WARNING("the choice of the plugin panel is not kept: {}",
                   stored.error().message);
  }
}

}  // namespace iv::plugin
