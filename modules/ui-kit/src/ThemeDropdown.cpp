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

std::optional<ThemePick> ThemeDropdown::draw(const ThemeDropdownSpec& i_spec,
                                             const Look& i_look) {
  // The System row, then a row for each theme id.
  std::array<DropdownOption, THEME_ID_MAX + 1U> options;
  options.at(0U) = {.label = "System", .italic = true};
  for (uint8_t id = 0U; id < THEME_ID_MAX; ++id) {
    const Palette& palette = Theme::palette(static_cast<ThemeId>(id));
    options.at(id + 1U) = {
        .label = palette.label,
        .chip = i_spec.followsSystem && id == i_spec.shown ? "system" : "",
        .groupStart = palette.mode == THEME_MODE_DARK};
  }
  const size_t chosen =
      i_spec.followsSystem ? 0U : static_cast<size_t>(i_spec.shown) + 1U;
  const auto picked =
      Dropdown::draw({.id = i_spec.id,
                      .icon = ICON_PALETTE,
                      .label = Theme::palette(i_spec.shown).label,
                      .options = options,
                      .chosen = chosen,
                      .width = WIDTH,
                      .listWidth = LIST_WIDTH},
                     i_look);
  if (!picked) {
    return std::nullopt;
  }
  if (*picked == 0U) {
    return ThemePick{};
  }
  return ThemePick{static_cast<ThemeId>(*picked - 1U)};
}

}  // namespace iv::ui
