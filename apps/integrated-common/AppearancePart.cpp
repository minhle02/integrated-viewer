#include "AppearancePart.h"

#include <utility>
#include <vector>

#include "iv/ui/Tokens.h"

namespace iv::apps {

options::OptionPart AppearancePart::make(
    const std::function<std::optional<std::string>()>& i_theme,
    const std::function<void(std::optional<std::string>)>& i_pick) {
  // System, then the themes, as the theme drop-down lists them.
  std::vector<options::OptionChoice> choices{
      {.value = std::string(SYSTEM), .label = "System"}};
  for (const ui::Palette& palette : ui::PALETTES) {
    choices.push_back({.value = std::string(palette.name),
                       .label = std::string(palette.label)});
  }
  options::OptionEntry theme{
      .spec = {.key = std::string(THEME_KEY),
               .title = "Theme",
               .description =
                   "The colors of the window. System follows the dark or "
                   "light mode of the computer. The Theme drop-down of the "
                   "menu bar sets the same option.",
               .kind = options::OPTION_KIND_CHOICE,
               .fallback = std::string(SYSTEM),
               .min = std::nullopt,
               .max = std::nullopt,
               .choices = std::move(choices)},
      .read = [i_theme]() -> options::OptionValue {
        return i_theme().value_or(std::string(SYSTEM));
      },
      .write = [i_pick](const options::OptionValue& i_value)
          -> std::expected<void, std::string> {
        const auto* const name = std::get_if<std::string>(&i_value);
        if (name == nullptr || *name == SYSTEM) {
          i_pick(std::nullopt);
        } else {
          i_pick(*name);
        }
        return {};
      },
      .reset = [i_pick] { i_pick(std::nullopt); }};
  std::vector<options::OptionEntry> entries;
  entries.push_back(std::move(theme));
  return {.id = std::string(ID),
          .title = "Appearance",
          .entries = std::move(entries)};
}

}  // namespace iv::apps
