#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "iv/integrated/app/IntegratedState.h"
#include "iv/ui/Tokens.h"

namespace iv::integrated {

// What the command line of iv_integrated_desktop asks for.
struct Options {
  std::optional<std::filesystem::path> adb;
  std::optional<std::filesystem::path> screenshot;
  // The ticket of another window, which this one goes on from.
  std::optional<std::string> fork;
  // At the left end of the menu bar, and in the name of the window.
  std::optional<std::string> title;
  // The page and the layout that a picture shows.
  Page page = PAGE_INTEGRATED;
  Layout layout = LAYOUT_MIRROR_TERMINAL_LOGCAT;
  // The theme that a picture shows. Empty: the theme of the system.
  std::optional<ui::ThemeId> theme;
};

class OptionsParser {
 public:
  // --adb PATH, --fork TICKET, --title TEXT, and for a picture --screenshot
  // FILE with a theme after it if wanted, --page integrated|logcat, and
  // --layout with the key of a layout, in any order. Nothing if the words make
  // no sense.
  static std::optional<Options> parse(
      const std::vector<std::string>& i_arguments);
};

}  // namespace iv::integrated
