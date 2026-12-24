#pragma once

#include <optional>
#include <string>

namespace iv::platform {

// The title that the site gives the page, for the menu bar and the tab. Web
// only, main thread only.
class PageTitle {
 public:
  // window.ivRemote.title if it is a string, else window.ivTitle if it is a
  // string, else none.
  static std::optional<std::string> read();
};

}  // namespace iv::platform
