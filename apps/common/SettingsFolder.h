#pragma once

#include <expected>
#include <filesystem>
#include <string_view>

#include "iv/base/Error.h"

namespace iv::apps {

// Where an app with a window keeps its settings.
class SettingsFolder {
 public:
  // The folder of a profile: <the folder the system gives to applications for
  // their settings>/profiles/<profile>/. On macOS the first is in
  // ~/Library/Application Support, and on Windows in %APPDATA%. The folders are
  // not made here.
  static std::expected<std::filesystem::path, base::Error> of(
      std::string_view i_profile);
};

}  // namespace iv::apps
