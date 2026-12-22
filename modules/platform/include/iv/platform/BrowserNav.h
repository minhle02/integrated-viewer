#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace iv::platform {

// A button that the site added to the navigation bar with window.ivNav.
struct NavButton {
  uint32_t id = 0U;
  // The name of a Lucide icon, as the site wrote it.
  std::string icon;
  std::string title;
};

// The buttons that the page's window.ivNav holds (apps/integrated-web/
// NavButtons.js). A page without it has none. Web only, main thread only.
class BrowserNav {
 public:
  // i_wake is called when the buttons change. It may be called from any
  // thread, and before the constructor returns.
  explicit BrowserNav(std::function<void()> i_wake);
  ~BrowserNav();
  BrowserNav(const BrowserNav&) = delete;
  BrowserNav& operator=(const BrowserNav&) = delete;

  // The buttons, in the order that the site added them. The list is read again
  // only after a change.
  const std::vector<NavButton>& buttons();

  // Runs the click of a button of the site. A button that is gone is ignored.
  static void press(uint32_t i_id);

  // The buttons in the text that the browser side gives: records that end with
  // '\x1e', each with the id, the icon and the title, which end with '\x1f'.
  static std::vector<NavButton> parse(const std::string& i_text);

 private:
  std::function<void()> m_wake;
  std::vector<NavButton> m_buttons;
  // The version of the list that m_buttons holds. Not any real version before
  // the first read.
  double m_version = -1.0;
};

}  // namespace iv::platform
