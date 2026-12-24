#include "ThemeSettings.h"

#include <string>

#include "iv/base/Log.h"
#include "iv/kvstorage/SettingKey.h"
#include "iv/ui/Theme.h"

namespace iv::apps {
namespace {

constexpr std::string_view THEME_KEY = "theme";

kvstorage::SettingKey themeKey() {
  return {std::string(ThemeSettings::SECTION), std::string(THEME_KEY)};
}

}  // namespace

std::optional<ui::ThemeId> ThemeSettings::read(
    const kvstorage::Store* const i_store) {
  if (i_store == nullptr) {
    return std::nullopt;
  }
  return ui::Theme::find(i_store->getOr(themeKey(), std::string()));
}

void ThemeSettings::write(kvstorage::Store& o_store,
                          const std::optional<ui::ThemeId> i_theme) {
  o_store.setVersion(SECTION, VERSION);
  if (!i_theme) {
    o_store.remove(themeKey());
    return;
  }
  const auto stored =
      o_store.set(themeKey(), std::string(ui::Theme::palette(*i_theme).name));
  if (!stored) {
    IV_LOG_WARNING("the theme is not kept: {}", stored.error().message);
  }
}

}  // namespace iv::apps
