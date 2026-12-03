#include "iv/logcat/app/log/LogUpdate.h"

#include <utility>
#include <vector>

#include "iv/logcat/app/rows/RowList.h"
#include "iv/logcat/app/rows/RowListUpdate.h"
#include "iv/mvu/Compose.h"

namespace iv::logcat {
namespace {

// Keeps the detail on the row selected last, which may take a fetch to arrive.
void showSelected(LogState& o_state) {
  const auto& selection = o_state.rows.selection;
  if (!selection ||
      (o_state.detail && o_state.detail->row != selection->cursor)) {
    o_state.detail.reset();
  }
  if (selection && !o_state.detail) {
    if (const Row* const row = RowList::at(o_state.rows, selection->cursor)) {
      o_state.detail = LogDetail{selection->cursor, *row};
    }
  }
}

}  // namespace

mvu::Step<LogState, LogOut> LogUpdate::apply(LogState i_state,
                                             const LogMsg& i_msg) {
  std::vector<LogOut> out =
      mvu::Compose::child<RowListUpdate>(i_state.rows, i_msg);
  showSelected(i_state);
  return {std::move(i_state), std::move(out)};
}

}  // namespace iv::logcat
