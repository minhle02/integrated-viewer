#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>

namespace iv::platform {

// What of the environment says where adb is. Each is empty if not set.
struct AdbSearch {
  std::string androidHome;  // ANDROID_HOME
  std::string home;         // HOME
  std::string path;         // PATH
};

// Finds the adb program.
class AdbLocator {
 public:
  // The first of these that is there: i_chosen, the platform-tools of
  // ANDROID_HOME, those of the SDK where Android Studio puts it on macOS, and
  // the folders of PATH. A chosen file that is not there is not replaced.
  static std::optional<std::filesystem::path> find(
      const std::optional<std::filesystem::path>& i_chosen,
      const AdbSearch& i_search);

  // The search as this process's environment has it.
  static AdbSearch environment();

  // The port of the adb server: i_chosen, which is what
  // ANDROID_ADB_SERVER_PORT holds, if it is a port, and otherwise 5037. adb
  // itself uses the same variable.
  static uint16_t serverPort(const std::string& i_chosen);

  // That of this process's environment.
  static uint16_t serverPort();
};

}  // namespace iv::platform
