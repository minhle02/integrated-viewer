#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace iv::apps {

// The name of the window of the desktop app, and of the tab of the web page.
class WindowTitle {
 public:
  // "<title> — <app>", or "<app>" with no title or an empty one.
  static std::string of(const std::optional<std::string>& i_title,
                        std::string_view i_app);
};

}  // namespace iv::apps
