#pragma once

#include <optional>
#include <string>

namespace iv::platform {

// The tabs of this page. Web only, main thread only.
class BrowserWindow {
 public:
  // Opens this page again in a new tab, with "#<i_fragment>" as its fragment.
  // False if the browser refused, as a pop-up blocker does. Call it soon after
  // a click: browsers refuse a new tab otherwise.
  static bool openPage(const std::string& i_fragment);

  // Opens a URL in a new tab, which has no way back to this page. False if the
  // browser refused, as openPage.
  static bool openUrl(const std::string& i_url);

  // The text after "#<i_key>=" in the fragment of this page's address, decoded
  // as the address has it, or none. The fragment is then taken out of the
  // address, so that a reload does not find it again.
  static std::optional<std::string> takeFragment(const std::string& i_key);
};

}  // namespace iv::platform
