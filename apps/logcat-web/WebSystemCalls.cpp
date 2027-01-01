#include "WebSystemCalls.h"

#include <expected>
#include <string>

#include "iv/platform/BrowserWindow.h"

namespace iv::web {

apps::WindowSystemAccess::Calls WebSystemCalls::make() {
  return {.openUrl =
              [](const std::string& i_url) -> std::expected<void, std::string> {
    if (!platform::BrowserWindow::openUrl(i_url)) {
      return std::unexpected(std::string(plugin::SystemAccess::BLOCKED));
    }
    return {};
  }};
}

}  // namespace iv::web
