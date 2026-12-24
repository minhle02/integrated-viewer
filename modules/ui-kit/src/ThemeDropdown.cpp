#include "iv/ui/ThemeDropdown.h"

#include <array>
#include <cstdint>

#include "iv/ui/Dropdown.h"
#include "iv/ui/Icons.h"
#include "iv/ui/Theme.h"

namespace iv::ui {
namespace {

constexpr float LIST_WIDTH = 210.0F;

}  // namespace

std::optional<ThemeId> ThemeDropdown::draw(const ThemeDropdownSpec& i_spec,
                                           const Look& i_look) {
  std::array<DropdownOption, THEME_ID_MAX> options;
  for (uint8_t id = 0U; id < THEME_ID_MAX; ++id) {
    const Palette& palette = Theme::palette(static_cast<ThemeId>(id));
    options.at(id) = {
        .label = palette.label,
        .chip = i_spec.followsSystem && id == i_spec.shown ? "system" : "",
        .groupStart = palette.mode == THEME_MODE_DARK};
  }
  const auto picked =
      Dropdown::draw({.id = i_spec.id,
                      .icon = ICON_PALETTE,
                      .label = Theme::palette(i_spec.shown).label,
                      .options = options,
                      .chosen = static_cast<size_t>(i_spec.shown),
                      .width = WIDTH,
                      .listWidth = LIST_WIDTH},
                     i_look);
  if (!picked) {
    return std::nullopt;
  }
  return static_cast<ThemeId>(*picked);
}

}  // namespace iv::ui
