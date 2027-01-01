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
  // The page and the layout that a picture shows. pluginPage: of PAGE_PLUGIN.
  Page page = PAGE_INTEGRATED;
  PluginPageRef pluginPage;
  // A folder of plugins after the others, such as the examples of the docs.
  std::optional<std::filesystem::path> plugins;
  Layout layout = LAYOUT_MIRROR_TERMINAL_LOGCAT;
  // The theme that a picture shows. Empty: the theme of the system.
  std::optional<ui::ThemeId> theme;
  // The logs to open at the start, on the Logcat page.
  std::vector<std::filesystem::path> files;
  // What a picture of the Logcat page sets up before it is saved.
  std::optional<std::string> quickMessage;  // quick filter on the message
  std::optional<std::string> search;
  std::optional<std::string> colorTag;  // a color filter on this tag
  std::optional<std::string> hideTag;   // a negative filter on this tag
  std::optional<std::string> from;      // the time filter, such as 14:05
  std::optional<std::string> to;
  std::optional<uint32_t> lines;  // the most lines of a message
  bool select = false;            // a line selected
  bool bookmark = false;          // the first two lines bookmarked
  bool filterDialog = false;      // the dialog for a new filter, open
  bool order = false;             // the files chosen, not opened yet
  bool stream = false;            // a stream from the device started
  bool pause = false;             // that stream's view paused
};

class OptionsParser {
 public:
  // --adb PATH, --fork TICKET, --title TEXT, --plugins FOLDER and files, and
  // for a picture --screenshot FILE with a theme after it if wanted, --page
  // integrated|logcat|settings|plugin:NAME/ID, and --layout with the key of a
  // layout, in any order. After --screenshot, these words set up the Logcat
  // page: dark, light or a theme name, select, bookmark, filter, order, stream,
  // pause, --quick TEXT, --search TEXT, --color-tag TEXT, --hide-tag TEXT,
  // --from TIME, --to TIME and --lines N, from 1 to 10. Any other word that
  // does not start with -- is a file. Nothing if the words make no sense.
  static std::optional<Options> parse(
      const std::vector<std::string>& i_arguments);
};

}  // namespace iv::integrated
