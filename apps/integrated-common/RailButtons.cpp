#include "RailButtons.h"

#include <string>
#include <utility>

#include "iv/plugin/core/IconNames.h"

namespace iv::apps {

std::vector<integrated::RailButton> RailButtons::of(
    const std::span<const platform::NavButton> i_buttons) {
  std::vector<integrated::RailButton> buttons;
  buttons.reserve(i_buttons.size());
  for (const platform::NavButton& button : i_buttons) {
    std::string glyph = plugin::IconNames::glyphOf(button.icon)
                            .value_or(plugin::IconNames::glyphOf(UNKNOWN_ICON)
                                          .value_or(std::string()));
    buttons.push_back({std::move(glyph), button.title});
  }
  return buttons;
}

}  // namespace iv::apps
