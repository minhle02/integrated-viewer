#pragma once

#include <array>
#include <span>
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
  // The set that the filter goes to.
  SetId set = 0U;
  // The patterns as typed: PID, TID, tag and message.
  std::array<std::string, 4> patterns;
  std::array<bool, 4> matchCase = {};
  SuggestMemory suggest;
};

class FilterDialog {
 public:
  // i_set is 0 for the first set.
  static void openNew(FilterDialogMemory& o_memory, SetId i_set = 0U);
  static void openEdit(FilterDialogMemory& o_memory, const FilterItem& i_item,
                       SetId i_set);

  // i_suggester suggests values for the four patterns, or is null.
  static void draw(std::span<const NamedFilters> i_sets, const ui::Look& i_look,
                   FieldSuggester* i_suggester, FilterDialogMemory& o_memory,
                   const mvu::Dispatch<FiltersMsg>& i_dispatch);
};

}  // namespace iv::logcat
