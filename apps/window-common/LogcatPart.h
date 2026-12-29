#pragma once

#include <functional>
#include <span>
#include <string_view>

#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/MaxLines.h"
#include "iv/options/OptionCatalog.h"

namespace iv::apps {

// The Logcat part of the settings page: the most lines of a message, one option
// for each view of the log that the program has. It reads and writes the state
// of the logcat app, which keeps it between runs.
class LogcatPart {
 public:
  static constexpr std::string_view ID = "logcat";
  static constexpr std::string_view PAGE_KEY = "pageMaxLines";
  static constexpr std::string_view WIDGET_KEY = "widgetMaxLines";

  // i_read gives the numbers now. i_set takes a new one.
  static options::OptionPart make(
      const std::span<const logcat::LogViewKind> i_views,
      const std::function<logcat::MaxLinesOfViews()>& i_read,
      const std::function<void(logcat::MaxLinesSet)>& i_set);
};

}  // namespace iv::apps
