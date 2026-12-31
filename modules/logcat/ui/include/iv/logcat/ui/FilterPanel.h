#pragma once

#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>

#include "iv/logcat/app/filters/FiltersMsg.h"
#include "iv/logcat/app/filters/FiltersState.h"
#include "iv/logcat/core/Filter.h"
#include "iv/logcat/ui/FilterDialog.h"
#include "iv/mvu/Dispatch.h"
#include "iv/ui/Look.h"

namespace iv::logcat {

enum TransferKind : uint8_t {
  TRANSFER_KIND_IMPORT = 0,
  TRANSFER_KIND_EXPORT,
  TRANSFER_KIND_MAX,
};

// The user asked to import or to export. The app around the view opens the
// window for it.
struct FilterTransfer {
  TransferKind kind = TRANSFER_KIND_IMPORT;
  // Of an export: the set that is picked. None: all of them.
  std::optional<SetId> set;
};

struct FilterPanelMemory {
  // The filter whose buttons are shown.
  std::optional<FilterId> selected;
  // The set that is being renamed, the text of its field, and whether the
  // field is to take the keyboard.
  std::optional<SetId> renaming;
  std::string name;
  bool focusName = false;
  // New set was pressed while there were so many sets: the new one is renamed.
  std::optional<size_t> setsBeforeNew;
  // The set whose menu is open.
  SetId menuSet = 0U;
  // The set that the user is asked about before it is deleted.
  std::optional<SetId> deleting;
};

// The filter sets, with the quick filter under them.
class FilterPanel {
 public:
  // i_canTransfer: the app can import and export.
  static std::optional<FilterTransfer> draw(
      const FiltersState& i_state, const ui::Look& i_look, bool i_canTransfer,
      FilterPanelMemory& o_memory, FilterDialogMemory& o_dialog,
      const mvu::Dispatch<FiltersMsg>& i_dispatch);
};

}  // namespace iv::logcat
