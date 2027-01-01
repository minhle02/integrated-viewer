#pragma once

// What the plugins reach of the system beside the app: a port. The window gives
// it.

#include <expected>
#include <memory>
#include <string>
#include <string_view>

#include "iv/plugin/core/TempFiles.h"

namespace iv::plugin {

// Calls come on the UI thread and return at once.
class SystemAccess {
 public:
  // The reasons that a plugin tells apart.
  static constexpr std::string_view BAD_URL = "bad url";
  static constexpr std::string_view BLOCKED = "blocked";
  static constexpr std::string_view NO_DIALOG = "no dialog";

  SystemAccess() = default;
  SystemAccess(const SystemAccess&) = delete;
  SystemAccess& operator=(const SystemAccess&) = delete;
  virtual ~SystemAccess() = default;

  // Asks the user where to write a file, which starts with this name. It gives
  // the path. Never null.
  virtual std::shared_ptr<FileJob> chooseSaveFile(
      const std::string& i_name) = 0;
  // Opens the URL outside the app: in a new tab, or in the browser of the
  // system. Only http and https.
  virtual std::expected<void, std::string> openUrl(
      const std::string& i_url) = 0;
};

}  // namespace iv::plugin
