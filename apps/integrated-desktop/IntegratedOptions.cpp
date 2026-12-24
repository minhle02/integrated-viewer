#include "IntegratedOptions.h"

#include <algorithm>
#include <cstddef>
#include <string_view>

#include "iv/base/PathText.h"
#include "iv/ui/Theme.h"

namespace iv::integrated {

std::optional<Options> OptionsParser::parse(
    const std::vector<std::string>& i_arguments) {
  Options options;
  for (size_t index = 0U; index < i_arguments.size(); ++index) {
    const std::string_view word = i_arguments[index];
    if ((word != "--adb" && word != "--screenshot" && word != "--fork" &&
         word != "--title" && word != "--page" && word != "--layout") ||
        index + 1U >= i_arguments.size()) {
      return std::nullopt;
    }
    const std::string& value = i_arguments[++index];
    if (word == "--adb") {
      options.adb = base::PathText::fromUtf8(value);
    } else if (word == "--screenshot") {
      options.screenshot = base::PathText::fromUtf8(value);
      // A theme word may come after the file name.
      if (index + 1U < i_arguments.size() &&
          !i_arguments[index + 1U].starts_with("--")) {
        const std::string_view name = i_arguments[++index];
        if (name == "dark" || name == "light") {
          options.theme = ui::Theme::forSystem(name == "dark");
        } else {
          options.theme = ui::Theme::find(name);
          if (!options.theme) {
            return std::nullopt;
          }
        }
      }
    } else if (word == "--fork") {
      options.fork = value;
    } else if (word == "--title") {
      options.title = value;
    } else if (word == "--layout") {
      const auto* const found =
          std::ranges::find(LAYOUTS, value, &LayoutGrid::key);
      if (found == LAYOUTS.end()) {
        return std::nullopt;
      }
      options.layout = static_cast<Layout>(found - LAYOUTS.begin());
    } else if (value == "logcat") {
      options.page = PAGE_LOGCAT;
    } else if (value != "integrated") {
      return std::nullopt;
    }
  }
  return options;
}

}  // namespace iv::integrated
