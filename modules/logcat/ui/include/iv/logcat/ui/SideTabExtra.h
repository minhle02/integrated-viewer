#pragma once

#include <string_view>

#include "iv/ui/Look.h"

namespace iv::logcat {

// One more tab of the side panel, which the window fills. Logcat does not know
// what is in it.
class SideTabExtra {
 public:
  virtual ~SideTabExtra() = default;
  // False: there is no such tab now.
  virtual bool isOffered() const = 0;
  virtual std::string_view label() const = 0;
  // In the current Dear ImGui area: the tab, over the selected line. Called
  // only while the tab shows.
  virtual void draw(const ui::Look& i_look) = 0;
};

}  // namespace iv::logcat
