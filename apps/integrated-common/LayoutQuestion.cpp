#include "LayoutQuestion.h"

#include <cstddef>
#include <format>
#include <vector>

#include "iv/scrcpy/ui/DisplayLabel.h"

namespace iv::apps {
namespace {

// "Mirror 2 on Display 2", or "Mirror 2" with no display: the name of the
// View panel, and the display that the mirror shows.
std::string mirrorOf(const scrcpy::MirrorState& i_state,
                     const std::string& i_name) {
  const std::string display = scrcpy::DisplayLabel::ofMirror(i_state);
  return display.empty() ? i_name : i_name + " on " + display;
}

}  // namespace

std::string LayoutQuestion::of(const integrated::WidgetSet i_stopping,
                               const scrcpy::MirrorState& i_first,
                               const scrcpy::MirrorState& i_second) {
  std::vector<std::string> parts;
  if (i_stopping.test(integrated::WIDGET_SCRCPY)) {
    parts.push_back(mirrorOf(i_first, "Mirror 1"));
  }
  if (i_stopping.test(integrated::WIDGET_TERMINAL)) {
    parts.emplace_back("the terminal");
  }
  if (i_stopping.test(integrated::WIDGET_LOGCAT)) {
    parts.emplace_back("the logcat stream");
  }
  if (i_stopping.test(integrated::WIDGET_SCRCPY_2)) {
    parts.push_back(mirrorOf(i_second, "Mirror 2"));
  }
  std::string names;
  for (size_t index = 0U; index < parts.size(); ++index) {
    if (index > 0U) {
      names += index + 1U == parts.size() ? " and " : ", ";
    }
    names += parts[index];
  }
  if (names.empty()) {
    names = "nothing";
  }
  return std::format("Changing the layout will stop {}. Are you sure?", names);
}

}  // namespace iv::apps
