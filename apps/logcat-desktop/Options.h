#pragma once

#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "iv/ui/Tokens.h"

namespace iv::desktop {

// What the command line asks for.
struct Options {
  std::vector<std::filesystem::path> files;  // to open at the start
  std::optional<std::filesystem::path> adb;  // the adb program to use
  // The ticket of another window, which this one goes on from.
  std::optional<std::string> fork;
  // At the left end of the menu bar, and in the name of the window.
  std::optional<std::string> title;
  // Where to save one picture of the window, drawn hidden, then quit. The rest
  // sets up what it shows.
  std::optional<std::filesystem::path> screenshot;
  // The theme of the picture. Empty: the theme of the system.
  std::optional<ui::ThemeId> theme;
  std::optional<std::string> quickMessage;  // quick filter on the message
  std::optional<std::string> search;
  std::optional<std::string> colorTag;  // a color filter on this tag
  std::optional<std::string> hideTag;   // a negative filter on this tag
  bool select = false;                  // a line selected
  bool bookmark = false;                // the first two lines bookmarked
  bool filterDialog = false;            // the dialog for a new filter, open
  bool order = false;                   // the files chosen, not opened yet
  bool stream = false;                  // a stream from the device picked
  bool pause = false;                   // that stream's view paused
};

class OptionsParser {
 public:
  // Files; or --screenshot and a file for the picture, then any of dark, light,
  // a theme name such as stone-light, select, bookmark, filter, order, stream,
  // pause, --quick TEXT, --search TEXT, --color-tag TEXT, --hide-tag TEXT and
  // files. --adb PATH, --fork TICKET and --title TEXT may be given either way.
  // Nothing if the words make no sense.
  static std::optional<Options> parse(
      const std::span<const char* const> i_arguments);
};

}  // namespace iv::desktop
