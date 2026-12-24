#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

#include "iv/kvstorage/Store.h"
#include "iv/ui/Tokens.h"

namespace iv::apps {

// The theme that the user picked, between runs, and where it is kept: the
// section ui.theme. The integrated app and the logcat app share it. It is the
// only part of the apps that knows the name of its key.
class ThemeSettings {
 public:
  static constexpr int64_t VERSION = 1;
  static constexpr std::string_view SECTION = "ui.theme";
  // The theme that the store has. Empty with no store, no key, or a name that
  // no theme has: the app then follows the system.
  static std::optional<ui::ThemeId> read(const kvstorage::Store* i_store);
  // Keeps the theme. Empty: removes it, so the app follows the system. Logs a
  // warning if the store cannot keep it.
  static void write(kvstorage::Store& o_store,
                    std::optional<ui::ThemeId> i_theme);
};

}  // namespace iv::apps
