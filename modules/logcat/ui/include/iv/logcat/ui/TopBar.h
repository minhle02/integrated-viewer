#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/files/FilesMsg.h"
#include "iv/logcat/app/filters/FiltersMsg.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/save/SaveMsg.h"
#include "iv/logcat/app/save/SaveState.h"
#include "iv/logcat/app/search/SearchMsg.h"
#include "iv/logcat/app/search/SearchState.h"
#include "iv/logcat/app/stream/StreamMsg.h"
#include "iv/logcat/app/stream/StreamState.h"
#include "iv/logcat/ui/QuickFilterBar.h"
#include "iv/logcat/ui/RecentDropDown.h"
#include "iv/logcat/ui/StreamControls.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// The theme the user chose. It is not remembered between runs.
enum ThemeChoice : uint8_t {
  THEME_CHOICE_SYSTEM = 0,
  THEME_CHOICE_DARK,
  THEME_CHOICE_LIGHT,
  THEME_CHOICE_MAX,
};

struct TopBarMemory {
  ThemeChoice theme = THEME_CHOICE_SYSTEM;
  // Which look, of those the theme drop-down lists. For now there is one.
  size_t themeName = 0U;
  QuickFilterMemory quick;
  // The drop-downs of the quick filter and of the search field, as one value.
  SuggestMemory suggest;
  // The user asked to go to the search field, which takes the keyboard in the
  // next frame that draws it.
  bool focusSearch = false;
};

struct TopBarInput {
  const FiltersState& filters;
  const SearchState& search;
  const StreamState& stream;
  const SaveState& save;
  bool following = false;  // whether the log is
  DeviceControls devices = DEVICE_CONTROLS_NONE;
  bool themeChoice = true;
  // New window, when the stream controls have no chooser.
  bool newWindow = false;
  bool canFork = false;
};

// Where the top bar's messages go.
struct TopBarOutput {
  mvu::Dispatch<FilesMsg> files;
  mvu::Dispatch<FiltersMsg> filters;
  mvu::Dispatch<SaveMsg> save;
  mvu::Dispatch<SearchMsg> search;
  mvu::Dispatch<StreamMsg> stream;
  // What is not of one feature: New window.
  mvu::Dispatch<AppMsg> app;
};

// The bar across the top, in two rows and up to four groups: opening files;
// the device and its stream; the quick filter with the level buttons, and the
// search; and the theme.
class TopBar {
 public:
  // The seconds after which it needs a frame, if it is waiting for typing to
  // pause.
  static std::optional<double> draw(const TopBarInput& i_input,
                                    const ui::Look& i_look,
                                    TopBarMemory& o_memory,
                                    const TopBarOutput& i_output);
};

}  // namespace iv::logcat
