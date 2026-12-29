#pragma once

#include <functional>
#include <span>
#include <string_view>

#include "iv/logcat/app/AppMsg.h"
#include "iv/logcat/app/AppState.h"
#include "iv/logcat/app/MaxLines.h"
#include "iv/options/OptionCatalog.h"

namespace iv::apps {

// The Logcat part of the settings page: the most lines of a message, one option
// for each view of the log that the program has, and the borders of the tables
// in all of them. It reads and writes the state of the logcat app, which keeps
// it between runs.
class LogcatPart {
 public:
  static constexpr std::string_view ID = "logcat";
  static constexpr std::string_view PAGE_KEY = "pageMaxLines";
  static constexpr std::string_view WIDGET_KEY = "widgetMaxLines";
  static constexpr std::string_view BORDERS_KEY = "tableBorders";

  // i_read gives the state now. i_send takes what the user set.
  static options::OptionPart make(
      const std::span<const logcat::LogViewKind> i_views,
      const std::function<const logcat::AppState&()>& i_read,
      const std::function<void(logcat::AppMsg)>& i_send);
};

}  // namespace iv::apps
