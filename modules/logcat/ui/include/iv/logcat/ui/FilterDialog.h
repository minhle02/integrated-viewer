#pragma once

#include <array>
#include <string>

#include "iv/logcat/app/filters/FiltersMsg.h"
#include "iv/logcat/app/filters/FiltersState.h"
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
};

class FilterDialog {
 public:
  static void openNew(FilterDialogMemory& o_memory);
  static void openEdit(FilterDialogMemory& o_memory, const FilterItem& i_item);

  static void draw(const ui::Look& i_look, FilterDialogMemory& o_memory,
                   const mvu::Dispatch<FiltersMsg>& i_dispatch);
};

}  // namespace iv::logcat
