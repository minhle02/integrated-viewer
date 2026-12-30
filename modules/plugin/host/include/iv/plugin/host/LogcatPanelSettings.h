#pragma once

#include <cstdint>
#include <string>
#include <string_view>

#include "iv/kvstorage/Store.h"
#include "iv/plugin/core/LogcatPanelChoice.h"

namespace iv::plugin {

// The choice of the tab of the logcat panels: its rules, and where it is kept
// between runs, the section plugins.logcat-panels. It is the only part of the
// app that knows the names of this section and its keys.
class LogcatPanelSettings {
 public:
  static constexpr int64_t VERSION = 1;
  static constexpr std::string_view SECTION = "plugins.logcat-panels";

  // With no store, or no section: nothing is hidden, opened or closed. An item
  // that is not text is skipped.
  static LogcatPanelChoice read(const kvstorage::Store* i_store);
  // Keeps the choice. An empty list removes its key.
  static void write(kvstorage::Store& o_store,
                    const LogcatPanelChoice& i_choice);

  static bool isShown(const LogcatPanelChoice& i_choice,
                      std::string_view i_name);
  // i_alone: it is the only one shown. One that the user did not touch is open
  // only then.
  static bool isOpen(const LogcatPanelChoice& i_choice, std::string_view i_name,
                     bool i_alone);
  static void setShown(LogcatPanelChoice& o_choice, const std::string& i_name,
                       bool i_shown);
  static void setOpen(LogcatPanelChoice& o_choice, const std::string& i_name,
                      bool i_open);
};

}  // namespace iv::plugin
