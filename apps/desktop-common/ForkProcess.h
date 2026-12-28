#pragma once

#include <filesystem>
#include <optional>
#include <string>

#include "DesktopHost.h"

namespace iv::desktop {

// A new window of a desktop app: a new process of this program, with the same
// adb and the same title, which goes on from a fork ticket.
class ForkProcess {
 public:
  static DesktopHost::OpenWindow opener(
      std::optional<std::filesystem::path> i_adb,
      std::optional<std::string> i_title);
};

}  // namespace iv::desktop
