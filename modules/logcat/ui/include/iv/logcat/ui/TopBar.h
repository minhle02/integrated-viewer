#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>

#include "iv/logcat/app/files/FilesMsg.h"
#include "iv/logcat/app/filters/FiltersMsg.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/app/save/SaveMsg.h"
#include "iv/logcat/app/save/SaveState.h"
#include "iv/logcat/app/search/SearchMsg.h"
#include "iv/logcat/app/search/SearchState.h"
#include "iv/logcat/app/stream/StreamMsg.h"
#include "iv/logcat/app/stream/StreamState.h"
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

// The fields that have a drop-down of recent values: the four of the quick
// filter, then the search.
enum SuggestField : uint8_t {
  SUGGEST_FIELD_PID = 0,
  SUGGEST_FIELD_TID,
  SUGGEST_FIELD_TAG,
  SUGGEST_FIELD_MESSAGE,
  SUGGEST_FIELD_SEARCH,
  SUGGEST_FIELD_MAX,
};

struct TopBarMemory {
  ThemeChoice theme = THEME_CHOICE_SYSTEM;
  // Which look, of those the theme drop-down lists. For now there is one.
  size_t themeName = 0U;
  // Whether each quick field matches case, while it is empty.
  std::array<bool, 4> matchCase = {};
  // When a quick field was last typed in, until that has been applied.
  std::optional<double> typedAt;
  // The user asked to go to the search field, which takes the keyboard in the
  // next frame that draws it.
  bool focusSearch = false;
  // The field whose drop-down is open. It opens when its field gets the
  // keyboard or is typed in, and closes when the user leaves the field, or
  // picks a value.
  std::optional<SuggestField> open;
  // The row of the open drop-down that the keys chose. None at first, so that
  // Enter keeps the text.
  std::optional<size_t> selected;
  // Whether the field of the open drop-down has the keyboard. A press of the
  // mouse on the drop-down takes it from the field, and the drop-down stays.
  bool keyboard = false;
};

struct TopBarInput {
  const FiltersState& filters;
  const SearchState& search;
  const StreamState& stream;
  const SaveState& save;
  bool following = false;      // whether the log is
  bool offersDevices = false;  // whether to show the devices at all
};

// Where the top bar's messages go.
struct TopBarOutput {
  mvu::Dispatch<FilesMsg> files;
  mvu::Dispatch<FiltersMsg> filters;
  mvu::Dispatch<SaveMsg> save;
  mvu::Dispatch<SearchMsg> search;
  mvu::Dispatch<StreamMsg> stream;
};

// The bar across the top, in two rows and four groups: opening files; the
// device and its stream; the quick filter with the level buttons, and the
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
