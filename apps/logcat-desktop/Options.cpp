#include "Options.h"

#include <string_view>

#include "iv/base/PathText.h"
#include "iv/ui/Theme.h"

namespace iv::desktop {

std::optional<Options> OptionsParser::parse(
    const std::span<const char* const> i_arguments) {
  Options options;
  size_t index = 0U;
  const auto next = [&i_arguments, &index]() -> std::optional<std::string> {
    if (index + 1U >= i_arguments.size()) {
      return std::nullopt;
    }
    return i_arguments[++index];
  };

  if (!i_arguments.empty() &&
      std::string_view(i_arguments[0]) == "--screenshot") {
    const auto file = next();
    if (!file) {
      return std::nullopt;
    }
    options.screenshot = base::PathText::fromUtf8(*file);
    ++index;
  }
  for (; index < i_arguments.size(); ++index) {
    const std::string_view word = i_arguments[index];
    // Without a picture to set up, every word is a file.
    const bool setsUp = options.screenshot.has_value();
    if (word == "--adb") {
      const auto adb = next();
      if (!adb) {
        return std::nullopt;
      }
      options.adb = base::PathText::fromUtf8(*adb);
    } else if (word == "--fork") {
      options.fork = next();
      if (!options.fork) {
        return std::nullopt;
      }
    } else if (word == "--title") {
      options.title = next();
      if (!options.title) {
        return std::nullopt;
      }
    } else if (setsUp && word == "stream") {
      options.stream = true;
    } else if (setsUp && word == "pause") {
      options.pause = true;
    } else if (setsUp && (word == "dark" || word == "light")) {
      options.theme = ui::Theme::forSystem(word == "dark");
    } else if (setsUp && ui::Theme::find(word)) {
      options.theme = ui::Theme::find(word);
    } else if (setsUp && word == "select") {
      options.select = true;
    } else if (setsUp && word == "bookmark") {
      options.bookmark = true;
    } else if (setsUp && word == "filter") {
      options.filterDialog = true;
    } else if (setsUp && word == "order") {
      options.order = true;
    } else if (setsUp && (word == "--quick" || word == "--search" ||
                          word == "--color-tag" || word == "--hide-tag")) {
      const auto text = next();
      if (!text) {
        return std::nullopt;
      }
      if (word == "--quick") {
        options.quickMessage = *text;
      } else if (word == "--search") {
        options.search = *text;
      } else if (word == "--color-tag") {
        options.colorTag = *text;
      } else {
        options.hideTag = *text;
      }
    } else {
      options.files.push_back(base::PathText::fromUtf8(word));
    }
  }
  return options;
}

}  // namespace iv::desktop
