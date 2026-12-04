#pragma once

#include <filesystem>
#include <optional>

namespace iv::platform {

// Where the running program is. Not for the web, and not yet for Windows.
class ExecutablePath {
 public:
  // The folder of its binary, or nothing if the system does not say.
  static std::optional<std::filesystem::path> folder();
};

}  // namespace iv::platform
