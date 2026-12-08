#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <string_view>

#include "iv/ui/Look.h"

namespace iv::ui {

struct TabBarSpec {
  const char* id = "tabs";
  std::span<const std::string_view> labels = {};
  uint32_t chosen = 0U;
};

// The titles of the tabs of a panel, in a row along its top. The chosen one is
// marked. The caller draws what is under it.
class TabBar {
 public:
  // The tab clicked, if one was and it was not the chosen one.
  static std::optional<uint32_t> draw(const TabBarSpec& i_spec,
                                      const Look& i_look);
};

}  // namespace iv::ui
