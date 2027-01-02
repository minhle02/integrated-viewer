#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/AppState.h"
#include "iv/logcat/app/files/FilesMsg.h"
#include "iv/logcat/app/filters/FiltersMsg.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/save/SaveMsg.h"
#include "iv/logcat/app/save/SaveState.h"
#include "iv/logcat/app/search/SearchMsg.h"
#include "iv/logcat/app/search/SearchState.h"
#include "iv/logcat/app/stream/StreamMsg.h"
#include "iv/logcat/app/stream/StreamState.h"
#include "iv/logcat/app/time/TimeMsg.h"
#include "iv/logcat/app/time/TimeState.h"
#include "iv/logcat/ui/FieldDropDown.h"
#include "iv/logcat/ui/QuickFilterBar.h"
#include "iv/logcat/ui/StreamControls.h"
#include "iv/logcat/ui/TimeButton.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

struct TopBarMemory {
  QuickFilterMemory quick;
  TimeMemory time;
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
  // The source whose log shows, if one does.
  const std::optional<ShownSource>& source;
  const FilesState& files;  // those it shows
  const TimeState& time;
  uint64_t lineCount = 0U;  // of the log, before any filter
  // Whether the filters let no line of the log through.
  bool isLogEmpty = false;
  bool following = false;  // whether the log is
  // Start, Stop or Retry, and pause: the app can reach devices.
  bool devices = false;
  // New window, under them.
  bool newWindow = false;
  bool canFork = false;
  // Suggests values for the quick filter, or null.
  FieldSuggester* suggester = nullptr;
};

// Where the top bar's messages go.
struct TopBarOutput {
  mvu::Dispatch<FilesMsg> files;
  mvu::Dispatch<FiltersMsg> filters;
  mvu::Dispatch<SaveMsg> save;
  mvu::Dispatch<SearchMsg> search;
  mvu::Dispatch<StreamMsg> stream;
  mvu::Dispatch<TimeMsg> time;
  // What is not of one feature: New window.
  mvu::Dispatch<AppMsg> app;
};

// The bar across the top, in two rows and up to three groups: opening files;
// the stream; and the time filter and the quick filter with the level buttons,
// and the search. The menu bar of the app has the device and the theme.
class TopBar {
 public:
  // The seconds after which it needs a frame, if it is waiting for typing to
  // pause, or for the days of a log that grows.
  static std::optional<double> draw(const TopBarInput& i_input,
                                    const ui::Look& i_look,
                                    TopBarMemory& o_memory,
                                    const TopBarOutput& i_output);
};

}  // namespace iv::logcat
