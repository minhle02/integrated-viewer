#pragma once

#include <optional>

#include "iv/logcat/app/filters/FiltersMsg.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/core/Filter.h"
#include "iv/logcat/ui/FilterDialog.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

struct FilterPanelMemory {
  // The filter whose buttons are shown.
  std::optional<FilterId> selected;
};

// The list of filters, with the quick filter under them.
class FilterPanel {
 public:
  static void draw(const FiltersState& i_state, const ui::Look& i_look,
                   FilterPanelMemory& o_memory, FilterDialogMemory& o_dialog,
                   const mvu::Dispatch<FiltersMsg>& i_dispatch);
};

}  // namespace iv::logcat
