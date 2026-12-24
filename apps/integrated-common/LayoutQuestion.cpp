#include "LayoutQuestion.h"

#include <cstddef>
#include <format>
#include <vector>

#include "iv/scrcpy/ui/DisplayLabel.h"

namespace iv::apps {
namespace {

// "the mirror of Display 2", or the words for a mirror with no display.
std::string mirrorOf(const scrcpy::MirrorState& i_state,
                     const std::string& i_without) {
  const std::string display = scrcpy::DisplayLabel::ofMirror(i_state);
  return display.empty() ? i_without : "the mirror of " + display;
}

}  // namespace

std::string LayoutQuestion::of(const integrated::WidgetSet i_stopping,
                               const scrcpy::MirrorState& i_first,
                               const scrcpy::MirrorState& i_second) {
  std::vector<std::string> parts;
  if (i_stopping.test(integrated::WIDGET_SCRCPY)) {
    parts.push_back(mirrorOf(i_first, "the first mirror"));
  }
  if (i_stopping.test(integrated::WIDGET_TERMINAL)) {
    parts.emplace_back("the terminal");
  }
  if (i_stopping.test(integrated::WIDGET_LOGCAT)) {
    parts.emplace_back("the logcat stream");
  }
  if (i_stopping.test(integrated::WIDGET_SCRCPY_2)) {
    parts.push_back(mirrorOf(i_second, "the second mirror"));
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
