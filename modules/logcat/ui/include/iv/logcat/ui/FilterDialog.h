#pragma once

#include <array>
#include <string>

#include "iv/logcat/app/filters/FiltersMsg.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/ui/FieldDropDown.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

// The filter being edited, which is not part of the app's state until it is
// applied.
struct FilterDialogMemory {
  bool open = false;
  bool isNew = true;
  FilterItem item;
  // The patterns as typed: PID, TID, tag and message.
  std::array<std::string, 4> patterns;
  std::array<bool, 4> matchCase = {};
  SuggestMemory suggest;
};

class FilterDialog {
 public:
  static void openNew(FilterDialogMemory& o_memory);
  static void openEdit(FilterDialogMemory& o_memory, const FilterItem& i_item);

  // i_suggester suggests values for the four patterns, or is null.
  static void draw(const ui::Look& i_look, FieldSuggester* i_suggester,
                   FilterDialogMemory& o_memory,
                   const mvu::Dispatch<FiltersMsg>& i_dispatch);
};

}  // namespace iv::logcat
