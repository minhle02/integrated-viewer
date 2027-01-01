#include "DesktopSystemCalls.h"

#include <string>
#include <utility>

#include "iv/base/Error.h"

namespace iv::desktop {

apps::WindowSystemAccess::Calls DesktopSystemCalls::make(ui::Window& i_window) {
  return {.chooseSaveFile =
              [&i_window](const std::string& i_name,
                          apps::WindowSystemAccess::Named i_done) {
                i_window.saveFile(i_name, std::move(i_done));
              },
          .openUrl =
              [](const std::string& i_url) {
                return ui::Window::openUrl(i_url).transform_error(
                    [](const base::Error& i_error) { return i_error.message; });
              }};
}

}  // namespace iv::desktop
