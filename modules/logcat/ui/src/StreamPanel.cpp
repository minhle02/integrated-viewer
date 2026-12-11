#include "iv/logcat/ui/StreamPanel.h"

#include <string>
#include <variant>

#include "iv/logcat/app/stream/StreamUpdate.h"
#include "iv/logcat/ui/Format.h"
#include "iv/ui/ListRow.h"
#include "iv/ui/SidePanel.h"
#include "iv/ui/Text.h"

namespace iv::logcat {

float StreamPanel::height() {
  return ui::CONTROL_HEIGHT + ui::SPACING_8 + ui::CONTROL_HEIGHT;
}

void StreamPanel::draw(const StreamState& i_state, const ui::Look& i_look) {
  ui::SidePanel::header("Stream", i_look);
  const bool active = StreamUpdate::isActive(i_state);
  // A stream that brought nothing leaves no file.
  if (i_state.file.path.empty() || (!active && i_state.lineCount == 0U)) {
    ui::Text::draw({.text = "Nothing was written.",
                    .kind = ui::TEXT_KIND_DIM,
                    .margin = ui::SPACING_8},
                   i_look);
    return;
  }
  const std::string name = Format::fileName(i_state.file.path);
  ui::ListRow::draw({.id = "capture",
                     .label = name,
                     .note = active ? "writing" : "kept 3 days"},
                    i_look);
}

}  // namespace iv::logcat
